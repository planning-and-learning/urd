// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The machinery behind urd/elements/keyed.hpp. Only urd's own headers include it.

#pragma once

#include "urd/elements/data.hpp"
#include "urd/elements/index.hpp"

#include <boost/mp11.hpp>
#include <concepts>
#include <cstddef>
#include <utility>

namespace urd
{
namespace detail
{
/// The first part of the key K, and the key without it.
template<typename K>
using first_part = boost::mp11::mp_front<boost::mp11::mp_rename<K, boost::mp11::mp_list>>;

template<typename K>
using rest_t = boost::mp11::mp_rename<boost::mp11::mp_pop_front<boost::mp11::mp_rename<K, boost::mp11::mp_list>>, key>;

template<typename P, typename... Ts>
[[nodiscard]] key<Ts...> rest_of([[maybe_unused]] key<P, Ts...> at) noexcept
{ return key<Ts...>(urd::get<Ts>(at)...); }

/// The key of the parts `known` followed by the parts of `rest`.
template<typename... Ps, typename... Ts>
[[nodiscard]] key<Ps..., Ts...> joined_key(key<Ps...> known, key<Ts...> rest) noexcept
{ return key<Ps..., Ts...>(urd::get<Ps>(known)..., urd::get<Ts>(rest)...); }
}  // namespace detail
}  // namespace urd
