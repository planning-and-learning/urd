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

namespace urd::detail
{
/// Whether T has its own operator== (what std::equal_to uses).
template<typename T>
concept OperatorEquals = requires(const T& lhs, const T& rhs) {
    { lhs == rhs } -> std::convertible_to<bool>;
};

/// The structural comparisons, each of what its values hold by `equal`: EqualTo's own (equal_value), or the content
/// comparison of what a record's members read as (urd/elements/content.hpp), so that both follow one rule for each
/// shape.

/// Two values by the first one's EqualTo.
inline constexpr auto equal_value = [](const auto& lhs, const auto& rhs) -> bool { return EqualTo<std::remove_cvref_t<decltype(lhs)>> {}(lhs, rhs); };

/// Two optionals: both empty, or holding equal values.
template<typename L, typename R, typename E>
constexpr bool equal_optionals(const L& lhs, const R& rhs, E equal)
{
    if (lhs.has_value() != rhs.has_value())
        return false;
    return !lhs.has_value() || equal(*lhs, *rhs);
}

/// Two variants (std's or cista's) of N alternatives each: holding the alternative at the same position, equal, or both
/// nothing. Over the one index both hold (std's get or cista's, found by argument-dependent lookup): a visit of both
/// would instantiate a dispatch table of every pair of alternatives, of which only those of one index meet.
template<std::size_t N, typename L, typename R, typename E>
constexpr bool equal_alternatives(const L& lhs, const R& rhs, E equal)
{
    if (lhs.index() != rhs.index())
        return false;
    return lhs.index() >= N || [&]<std::size_t... I>(std::index_sequence<I...> /*alternatives*/)
    { return ((lhs.index() == I && equal(get<I>(lhs), get<I>(rhs))) || ...); }(std::make_index_sequence<N> {});
}

/// Whether two of T are equal in every identifying member, without a tuple of them.
template<typename T, auto... Ms>
constexpr bool equal_members(const T& lhs, const T& rhs, Members<Ms...> /*members*/)
{ return (EqualTo<std::remove_cvref_t<member_read_t<T, Ms>>> {}(std::invoke(Ms, lhs), std::invoke(Ms, rhs)) && ...); }

/// Whether every identifying member of T is equality-comparable: what EqualTo of T requires, folded over the members,
/// so that no tuple of them is instantiated for a record (identity_t only names one).
template<typename T, auto... Ms>
consteval bool members_equality_comparable(Members<Ms...> /*members*/)
{ return (EqualityComparableByEqualTo<member_read_t<T, Ms>> && ...); }
}  // namespace urd::detail
