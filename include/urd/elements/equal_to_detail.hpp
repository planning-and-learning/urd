// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The machinery behind urd/elements/equal_to.hpp. Only urd's own headers include it.

#pragma once

#include "urd/elements/concepts.hpp"

#include <algorithm>
#include <functional>
#include <optional>
#include <ranges>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

namespace urd
{
namespace detail
{
/// Whether T has its own operator== (what std::equal_to uses).
template<typename T>
concept OperatorEquals = requires(const T& lhs, const T& rhs) {
    { lhs == rhs } -> std::convertible_to<bool>;
};

/// Whether two of T are equal in every identifying member, without a tuple of them.
template<typename T, auto... Ms>
constexpr bool equal_members(const T& lhs, const T& rhs, Members<Ms...> /*members*/)
{ return (EqualTo<std::remove_cvref_t<member_read_t<T, Ms>>> {}(std::invoke(Ms, lhs), std::invoke(Ms, rhs)) && ...); }

/// Whether every identifying member of T is equality-comparable: what EqualTo of T requires, folded over the members,
/// so that no tuple of them is instantiated for a record (identity_t only names one).
template<typename T, auto... Ms>
consteval bool members_equality_comparable(Members<Ms...> /*members*/)
{ return (EqualityComparableByEqualTo<member_read_t<T, Ms>> && ...); }
}  // namespace detail
}  // namespace urd
