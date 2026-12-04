// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/kinds.hpp"
#include "urd/registry/facts.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string_view>

namespace urd
{
namespace detail
{

/// A string literal as a template argument: a header's path, or a container's id.
template<std::size_t N>
struct fixed_string
{
    std::array<char, N> text {};

    consteval fixed_string(const char (&literal)[N]) { std::ranges::copy(literal, text.begin()); }

    /// From a string computed at compile time (a row's id), N its size plus the terminating zero.
    consteval explicit fixed_string(std::string_view computed) { std::ranges::copy(computed, text.begin()); }

    [[nodiscard]] constexpr const char* c_str() const noexcept { return text.data(); }
};

}  // namespace detail
}  // namespace urd

namespace urd::detail
{

/// The headers a file holding a Store of a container includes: a wrapper's part's first, then its own.
template<std::size_t N>
using header_list = std::array<std::string_view, N>;

template<std::size_t N>
constexpr header_list<N + 1> with_header(const header_list<N>& part, std::string_view own)
{
    auto result = header_list<N + 1> {};
    for (std::size_t each = 0; each < N; ++each)
        result[each] = part[each];
    result[N] = own;
    return result;
}

/// One entry of a kind's table (urd/registry/declarations.hpp): a declaration as values.
struct registry_entry
{
    std::string_view id;
    std::span<const std::string_view> headers;
    std::string_view kind;  ///< its kind's name (urd/kinds.hpp)
    property_set provides = property_set::roots();
    property_set relies_on;
    std::span<const tag> gives_elements;
    std::string_view description;
    std::string_view holds;
};

template<typename Decl>
constexpr registry_entry entry_of()
{
    return { Decl::id,        std::span<const std::string_view>(Decl::headers), Decl::kind::name,  Decl::provides,
             Decl::relies_on, std::span<const tag>(Decl::gives_elements),       Decl::description, Decl::holds };
}

/// The container declaration Decl names for spec S; declared only. The container's own header specializes it, so a
/// file names only the containers whose headers it includes.
template<typename Decl, typename S>
struct representation_of;

/// The declaration of container type R, with the roles R's template arguments make (its elements, its comparator or
/// hash): `declaration` and `roles`. Specialized beside each declaration; none for a type urd does not register.
template<typename R>
struct declaration_of
{
};

}  // namespace urd::detail
