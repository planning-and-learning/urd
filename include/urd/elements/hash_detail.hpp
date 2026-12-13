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

/// The structural hashes, each of what its value holds by `hash`: Hash's own (hash_value), or the content hash of what
/// a record's members read as (urd/elements/content.hpp), so that both follow one rule for each shape.

/// A value by its type's Hash.
inline constexpr auto hash_value = [](const auto& value) -> hash_t { return Hash<std::remove_cvref_t<decltype(value)>> {}(value); };

/// A range: its elements, in order, mixed into a zero seed.
template<typename R, typename H>
hash_t hash_elements(R&& range, H hash)
{
    hash_t seed = 0;
    for (auto&& element : std::forward<R>(range))
        seed = detail::mix_hash(static_cast<std::size_t>(seed), static_cast<std::size_t>(hash(element)));
    return seed;
}

/// An optional: whether it holds a value, then the value.
template<typename M, typename H>
hash_t hash_optional(const M& optional, H hash)
{
    hash_t seed = optional.has_value() ? 1 : 0;
    if (optional.has_value())
        seed = detail::mix_hash(static_cast<std::size_t>(seed), static_cast<std::size_t>(hash(*optional)));
    return seed;
}

/// A variant (std's or cista's) of N alternatives: the index it holds, then the alternative.
template<std::size_t N, typename V, typename H>
hash_t hash_alternative(const V& variant, H hash)
{
    hash_t seed = variant.index();
    if (variant.index() < N)
        visit([&seed, &hash](const auto& alternative)
              { seed = detail::mix_hash(static_cast<std::size_t>(seed), static_cast<std::size_t>(hash(alternative))); },
              variant);
    return seed;
}

/// What identifies a value, its parts (its identifying members): of one part, that part's own hash, so that a type
/// wrapping one value (urd::index) hashes as the value does; of several, mixed into a seed of their count.
template<typename H, typename... Ps>
hash_t hash_parts(H hash, const Ps&... parts)
{
    if constexpr (sizeof...(Ps) == 1)
        return hash(parts...);
    else
    {
        hash_t seed = sizeof...(Ps);
        ((seed = detail::mix_hash(static_cast<std::size_t>(seed), static_cast<std::size_t>(hash(parts)))), ...);
        return seed;
    }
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
{ return detail::hash_parts(hash_value, std::invoke(Ms, element)...); }

/// Whether every identifying member of T is hashable: what Hash of T requires, folded over the members, so that no
/// tuple of them is instantiated for a record (identity_t only names one).
template<typename T, auto... Ms>
consteval bool members_hashable(Members<Ms...> /*members*/)
{ return (Hashable<member_read_t<T, Ms>> && ...); }
}  // namespace detail
}  // namespace urd
