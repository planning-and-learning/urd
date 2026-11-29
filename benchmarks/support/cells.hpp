// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// What is measured, named: an experiment is one container's lifecycle on one shape of element (and small or not),
// "<container>/<key type>;<value type>[/small][#k]"; a cell is one experiment at one size, "<experiment>/<n>". The
// list of experiments (tests/tables/requests_table.cpp) and each container's benchmark (benchmarks/experiment.cpp) both name
// them here, so they cannot disagree. Every container is measured on its own; comparing two is reading their results
// (benchmarks/tools/record.py), never measuring them together.

#include "complexity.hpp"
#include "elements.hpp"
#include "grid.hpp"
#include "urd/format.hpp"
#include "urd/store.hpp"

#include <array>
#include <concepts>
#include <cstddef>
#include <fmt/format.h>
#include <iterator>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace urd::test
{

/// The sizes measured: elements; for a small request, its sizes; for a pool, a row's length.
inline constexpr std::array<std::size_t, 3> sizes { 1000, 10000, 100000 };
inline constexpr std::array<std::size_t, 2> small_sizes { 8, 64 };
inline constexpr std::array<std::size_t, 3> row_lengths { 16, 256, 4096 };

/// The shape of a request's elements: its key and value types as the request writes them, "<key>;<value>" ("-" for
/// none). Only containers measured on the same types are compared.
template<typename S>
struct key_of
{
    using type = void;
};

template<typename S>
    requires requires { typename S::key_type; }
struct key_of<S>
{
    using type = typename S::key_type;
};

template<typename S>
struct value_of
{
    using type = void;
};

template<typename S>
    requires requires { typename S::value_type; }
struct value_of<S>
{
    using type = typename S::value_type;
};

template<typename S>
    requires requires { typename S::mapped_type; }
struct value_of<S>
{
    using type = typename S::mapped_type;
};

template<typename S>
std::string shape_of_spec()
{
    // A part the request does not have (a set's value: void) is "-".
    const auto spelled = []<typename T>() -> std::string
    {
        if constexpr (std::is_void_v<T>)
            return "-";
        else
            return urd::spelling<T>();
    };
    return fmt::format("{};{}", spelled.template operator()<typename key_of<S>::type>(), spelled.template operator()<typename value_of<S>::type>());
}

/// The experiment of container R for the request spec S.
template<typename S>
std::string experiment_of(std::string_view container)
{ return std::string(container) + "/" + shape_of_spec<S>() + (urd::has<S, urd::small> ? "/small" : ""); }

/// Whether S's Store hands out handles to what it holds (a pool, slots): measured by its rows' lengths.
template<typename S>
inline constexpr bool by_handle = urd::detail::listed_facet<urd::detail::facet::pool, urd::detail::facets_of<typename S::kind>>
                                  || urd::detail::listed_facet<urd::detail::facet::slots, urd::detail::facets_of<typename S::kind>>;

template<typename S>
std::vector<std::size_t> sizes_of()
{
    if constexpr (urd::has<S, urd::small>)
        return { small_sizes.begin(), small_sizes.end() };
    else if constexpr (by_handle<S>)
        return { row_lengths.begin(), row_lengths.end() };
    else if constexpr (std::same_as<typename S::kind, urd::graph_kind> && urd::has<S, urd::constant_adjacency>)
        return { sizes.begin(), std::prev(sizes.end()) };  // a row of bits per vertex: n² bits, too many at the largest size
    else
        return { sizes.begin(), sizes.end() };
}

/// One experiment at one size: every operation its Store offers, timed in turn on the same Store.
struct cell
{
    std::string id;
    offers operations {};
    std::size_t size = 0;
};

}  // namespace urd::test
