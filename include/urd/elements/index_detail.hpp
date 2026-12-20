// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The machinery behind urd/elements/index.hpp. Only urd's own headers include it.

#pragma once

#include "urd/elements/concepts.hpp"
#include "urd/elements/requirements.hpp"

#include <boost/mp11.hpp>
#include <cassert>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

namespace urd
{
namespace detail
{
template<typename T>
using compressed_key_value_t = typename compressed_form<T>::key_value;
}  // namespace detail

/// What the part of tag T of a key holds: by default the number of a T (an index). A store that names its records
/// otherwise (a pool's handle of a compressed record, whose default names nothing, as a key's does) declares its handle
/// in compressed_form<T> (key_value, none); its key is then that tagged value, and whatever only compares, hashes,
/// stores and resolves keys takes it as it takes an index.
template<typename T>
using key_value_t = boost::mp11::mp_eval_if_c<!HandleKeyedKind<T>, std::uint32_t, detail::compressed_key_value_t, T>;

/// The value of the part of tag T that names nothing: an index's largest, or compressed_form<T>::none.
template<typename T>
consteval key_value_t<T> key_value_none() noexcept
{
    if constexpr (HandleKeyedKind<T>)
        return compressed_form<T>::none;
    else
        return std::numeric_limits<std::uint32_t>::max();
}

namespace detail
{
/// The part of a key that holds the value of T (key_value_t): one flat base per tag (not a std::tuple). A key of one
/// tag reads it as `.value` through its one base; a key of several, where `.value` is ambiguous, through get<T>().
template<typename T>
struct key_value_part
{
    key_value_t<T> value = key_value_none<T>();

    friend constexpr auto operator<=>(const key_value_part&, const key_value_part&) = default;
};
}  // namespace detail
}  // namespace urd
