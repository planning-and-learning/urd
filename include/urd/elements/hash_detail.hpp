// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The machinery behind urd/elements/hash.hpp. Only urd's own headers include it.

#pragma once

#include "urd/elements/concepts.hpp"

#include <boost/container_hash/detail/hash_mix.hpp>
#include <cstddef>
#include <functional>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

namespace urd
{
/// Mixes the hash of `value` into `seed` (urd/elements/hash.hpp).
template<Hashable T>
inline void hash_combine(hash_t& seed, const T& value);

namespace detail
{
/// `seed` with `hash` mixed in, as boost::hash_combine mixes an already-hashed std::size_t (whose boost::hash is the
/// value itself): without boost/container_hash/hash.hpp, which brings <complex>, <sstream>, Boost.Describe and the
/// hashes of every standard type into each includer.
[[nodiscard]] inline std::size_t mix_hash(std::size_t seed, std::size_t hash) noexcept
{
    // boost::hash_combine's offset: the fractional bits of the golden ratio.
    constexpr auto golden_ratio_bits = std::size_t { 0x9e3779b9 };
    return boost::hash_detail::hash_mix(seed + golden_ratio_bits + hash);
}

/// The hash of what identifies a type (urd::identity): of one member, that member's own hash, so that a type
/// wrapping one value (urd::index) hashes as the value does, without mixing it into a seed; of several, the tuple's.
template<typename M>
hash_t hash_identity(const std::tuple<M>& identity)
{ return Hash<std::remove_cvref_t<M>> {}(std::get<0>(identity)); }

template<typename... Ms>
hash_t hash_identity(const std::tuple<Ms...>& identity)
{ return Hash<std::tuple<Ms...>> {}(identity); }

/// The same hash, read from the element's members without a tuple of them.
template<typename T, auto... Ms>
hash_t hash_members(const T& element, Members<Ms...> /*members*/)
{
    if constexpr (sizeof...(Ms) == 1)
        return (Hash<std::remove_cvref_t<member_read_t<T, Ms>>> {}(std::invoke(Ms, element)), ...);
    else
    {
        hash_t seed = sizeof...(Ms);
        (urd::hash_combine(seed, std::invoke(Ms, element)), ...);
        return seed;
    }
}

/// Whether every identifying member of T is hashable: what Hash of T requires, folded over the members, so that no
/// tuple of them is instantiated for a record (identity_t only names one).
template<typename T, auto... Ms>
consteval bool members_hashable(Members<Ms...> /*members*/)
{ return (Hashable<member_read_t<T, Ms>> && ...); }
}  // namespace detail
}  // namespace urd
