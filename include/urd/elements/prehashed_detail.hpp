// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The machinery behind urd/elements/prehashed.hpp. Only urd's own headers include it.

#pragma once

#include "urd/elements/concepts.hpp"
#include "urd/elements/equal_to.hpp"
#include "urd/elements/hash.hpp"

#include <type_traits>

namespace urd
{
template<typename T>
struct prehashed;

namespace detail
{
/// Hash<T> that also takes a prehashed<T>, giving its hash: what urd's hash containers bind, so that each finds by a
/// key that carries its hash. Transparent, as the standard's heterogeneous lookup needs.
template<typename T>
struct prehash_hash : Hash<T>
{
    using is_transparent = void;
    using Hash<T>::operator();

    [[nodiscard]] constexpr hash_t operator()(const prehashed<T>& key) const noexcept { return key.hash; }
};

/// EqualTo<T> that also compares a prehashed<T> by its key: prehash_hash's partner.
template<typename T>
struct prehash_equal : EqualTo<T>
{
    using is_transparent = void;
    using EqualTo<T>::operator();

    [[nodiscard]] constexpr bool operator()(const prehashed<T>& lhs, const T& rhs) const { return EqualTo<T>::operator()(lhs.key, rhs); }

    [[nodiscard]] constexpr bool operator()(const T& lhs, const prehashed<T>& rhs) const { return EqualTo<T>::operator()(lhs, rhs.key); }
};
}  // namespace detail
}  // namespace urd
