// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The machinery behind urd/elements/less.hpp. Only urd's own headers include it.

#pragma once

#include "urd/elements/concepts.hpp"
#include "urd/elements/equal_to.hpp"

#include <algorithm>
#include <compare>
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
/// Whether T has its own operator< (what std::less uses).
template<typename T>
concept OperatorLess = requires(const T& lhs, const T& rhs) {
    { lhs < rhs } -> std::convertible_to<bool>;
};

/// Whether `lhs` comes before `rhs` by their identifying members M, Ms…, in order, as the tuple of them orders,
/// without one.
template<typename T, auto M, auto... Ms>
constexpr bool less_members(const T& lhs, const T& rhs)
{
    using Member = std::remove_cvref_t<member_read_t<T, M>>;
    // The members are read where they are compared, not bound to references first: GCC takes a reference bound to a
    // call's result for a possibly dangling one (-Wdangling-reference).
    if (Less<Member> {}(std::invoke(M, lhs), std::invoke(M, rhs)))
        return true;
    if constexpr (sizeof...(Ms) == 0)
        return false;
    else
        return !Less<Member> {}(std::invoke(M, rhs), std::invoke(M, lhs)) && less_members<T, Ms...>(lhs, rhs);
}

template<typename T, auto... Ms>
constexpr bool less_members(const T& lhs, const T& rhs, Members<Ms...> /*members*/)
{
    if constexpr (sizeof...(Ms) == 0)
        return false;
    else
        return less_members<T, Ms...>(lhs, rhs);
}

/// The Less a predicate of T uses on a U: T's, or with T void (transparent), U's.
template<typename T, typename U>
using order_of = Less<std::conditional_t<std::is_void_v<T>, std::remove_cvref_t<U>, T>>;

/// Whether every identifying member of T is ordered: what Less of T requires, folded over the members, so that no tuple
/// of them is instantiated for a record (identity_t only names one).
template<typename T, auto... Ms>
consteval bool members_ordered(Members<Ms...> /*members*/)
{ return (OrderedByLess<member_read_t<T, Ms>> && ...); }
}  // namespace detail
}  // namespace urd
