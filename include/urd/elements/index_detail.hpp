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
template<typename T>
struct key_value_of;

namespace detail
{
/// The part of a key that holds the value of T (key_value_of): one flat base per tag (not a std::tuple). A key of one
/// tag reads it as `.value` through its one base; a key of several, where `.value` is ambiguous, through get<T>().
template<typename T>
struct key_value_part
{
    typename key_value_of<T>::type value = key_value_of<T>::none;

    friend constexpr auto operator<=>(const key_value_part&, const key_value_part&) = default;
};
}  // namespace detail
}  // namespace urd
