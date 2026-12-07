// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/concepts.hpp"
#include "urd/elements/equal_to.hpp"
#include "urd/elements/less_detail.hpp"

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

/// @brief `Less` is our custom less-than comparator, like std::less.
///
/// Forwards to std::less by default.
/// Specializations can be injected into the namespace.
/// Every specialization must define a total order whose equivalence agrees
/// with `EqualTo`.
template<typename T>
struct Less
{
    constexpr bool operator()(const T& lhs, const T& rhs) const noexcept(noexcept(std::less<T> {}(lhs, rhs)))
        requires detail::OperatorLess<T>
    { return std::less<T> {}(lhs, rhs); }
};

template<std::floating_point T>
struct Less<T>
{
    constexpr bool operator()(T lhs, T rhs) const noexcept
    {
        const bool lhs_nan = urd::is_nan(lhs);
        const bool rhs_nan = urd::is_nan(rhs);

        if (lhs_nan || rhs_nan)
            return !lhs_nan && rhs_nan;

        return std::less<T> {}(lhs, rhs);
    }
};

template<typename... Ts>
struct Less<std::tuple<Ts...>>
{
    constexpr bool operator()(const std::tuple<Ts...>& lhs, const std::tuple<Ts...>& rhs) const
        requires(OrderedByLess<Ts> && ...)
    {
        // One fold over the members (not a recursion through them): the first that differs decides.
        auto less = false;
        [&]<std::size_t... I>(std::index_sequence<I...> /*members*/)
        { static_cast<void>((decides<I>(lhs, rhs, less) || ...)); }(std::index_sequence_for<Ts...> {});
        return less;
    }

private:
    /// Whether the members at I differ, `less` then whether lhs's is less.
    template<std::size_t I>
    static constexpr bool decides(const std::tuple<Ts...>& lhs, const std::tuple<Ts...>& rhs, bool& less)
    {
        using Element = std::remove_cvref_t<std::tuple_element_t<I, std::tuple<Ts...>>>;
        if (Less<Element> {}(std::get<I>(lhs), std::get<I>(rhs)))
        {
            less = true;
            return true;
        }
        return Less<Element> {}(std::get<I>(rhs), std::get<I>(lhs));
    }
};

/// A pair orders as the tuple of its two members.
/// A pair (std's or cista's), as the tuple of its two members.
template<template<typename, typename> typename P, typename T1, typename T2>
    requires pair_value<P<T1, T2>>
struct Less<P<T1, T2>>
{
    constexpr bool operator()(const P<T1, T2>& lhs, const P<T1, T2>& rhs) const
        requires OrderedByLess<T1> && OrderedByLess<T2>
    { return Less<std::tuple<const T1&, const T2&>> {}(std::tie(lhs.first, lhs.second), std::tie(rhs.first, rhs.second)); }
};

/// A value range orders as its elements, lexicographically.
template<typename R>
    requires value_range<R>
struct Less<R>
{
    constexpr bool operator()(const R& lhs, const R& rhs) const
        requires OrderedByLess<std::ranges::range_value_t<R>>
    { return std::ranges::lexicographical_compare(lhs, rhs, Less<std::ranges::range_value_t<R>> {}); }
};

template<typename T>
struct Less<std::reference_wrapper<T>>
{
    constexpr bool operator()(const std::reference_wrapper<T>& lhs, const std::reference_wrapper<T>& rhs) const
        noexcept(noexcept(Less<std::remove_cvref_t<T>> {}(lhs.get(), rhs.get())))
        requires OrderedByLess<T>
    { return Less<std::remove_cvref_t<T>> {}(lhs.get(), rhs.get()); }
};

/// Optionals (std's or cista's) order the empty one first, then by value.
template<optional_value M>
struct Less<M>
{
    constexpr bool operator()(const M& lhs, const M& rhs) const
        requires OrderedByLess<optional_value_t<M>>
    {
        if (lhs.has_value() != rhs.has_value())
            return !lhs.has_value();
        return lhs.has_value() && Less<optional_value_t<M>> {}(*lhs, *rhs);
    }
};

/// Variants (std's or cista's) order by the index they hold, then by the alternative.
template<template<typename...> typename V, typename... Ts>
    requires variant_value<V<Ts...>> && (detail::std_variant_type<V<Ts...>> || !detail::DerivedFromStdVariant<V<Ts...>>)
struct Less<V<Ts...>>
{
    constexpr bool operator()(const V<Ts...>& lhs, const V<Ts...>& rhs) const
        requires(OrderedByLess<Ts> && ...)
    {
        if (lhs.index() != rhs.index())
            return lhs.index() < rhs.index();
        // Over the one index both hold (std's get or cista's, found by argument-dependent lookup): a visit of both
        // variants instantiates a dispatch table of every pair of alternatives, of which only those of one index meet.
        return lhs.index() < sizeof...(Ts) && [&]<std::size_t... I>(std::index_sequence<I...> /*alternatives*/)
        { return ((lhs.index() == I && Less<Ts> {}(get<I>(lhs), get<I>(rhs))) || ...); }(std::index_sequence_for<Ts...> {});
    }
};

/// A class derived from a std::variant (a builder's urd::child: `variant_type` its base) as that
/// variant.
template<detail::DerivedFromStdVariant V>
    requires(!detail::std_variant_type<V>)
struct Less<V> : Less<typename V::variant_type>
{
};

/// An identified type orders as what identifies it (urd::identity); it also orders with what identifies it given
/// alone (identity_t, or its parts by value), so that a lookup may take it in place of the element.

template<Identifiable T>
struct Less<T>
{
    using is_transparent = void;

    constexpr bool operator()(const T& lhs, const T& rhs) const
        requires(detail::members_ordered<T>(urd::identifying_members_of<T>()))
    { return detail::less_members(lhs, rhs, urd::identifying_members_of<T>()); }

    template<identity_of<T> U>
    constexpr bool operator()(const T& lhs, const U& rhs) const
        requires OrderedByLess<identity_t<T>>
    { return Less<identity_t<T>> {}(urd::identity(lhs), rhs); }

    template<identity_of<T> U>
    constexpr bool operator()(const U& lhs, const T& rhs) const
        requires OrderedByLess<identity_t<T>>
    { return Less<identity_t<T>> {}(lhs, urd::identity(rhs)); }

    template<identity_of<T> U, identity_of<T> V>
    constexpr bool operator()(const U& lhs, const V& rhs) const
        requires OrderedByLess<identity_t<T>>
    { return Less<identity_t<T>> {}(lhs, rhs); }
};

/// Orders any two values by the first one's Less.
template<>
struct Less<void>
{
    using is_transparent = void;

    template<typename T, typename U>
        requires LessFor<Less<std::remove_cvref_t<T>>, T, U>
    constexpr bool operator()(const T& lhs, const U& rhs) const noexcept(noexcept(Less<std::remove_cvref_t<T>> {}(lhs, rhs)))
    { return Less<std::remove_cvref_t<T>> {}(lhs, rhs); }
};

/// A three-way comparison from Less, so that it shares its order.
template<typename T = void>
struct ThreeWayCompare
{
    using is_transparent = void;

    template<typename U = T, typename V = T>
        requires LessFor<detail::order_of<T, U>, U, V> && LessFor<detail::order_of<T, U>, V, U>
    constexpr std::strong_ordering operator()(const U& lhs, const V& rhs) const
    {
        using Compare = detail::order_of<T, U>;
        if (Compare {}(lhs, rhs))
            return std::strong_ordering::less;
        if (Compare {}(rhs, lhs))
            return std::strong_ordering::greater;
        return std::strong_ordering::equal;
    }
};

/// Gives Derived `==` and `<=>` by what identifies it (its identifying_members(), through EqualTo and ThreeWayCompare):
/// `struct Key : urd::compared_by_identity<Key> { … identifying_members() … };`.
template<typename Derived>
struct compared_by_identity
{
    friend constexpr bool operator==(const Derived& lhs, const Derived& rhs)
        requires Identifiable<Derived>
    { return EqualTo<Derived> {}(lhs, rhs); }

    friend constexpr std::strong_ordering operator<=>(const Derived& lhs, const Derived& rhs)
        requires Identifiable<Derived> && std::invocable<ThreeWayCompare<Derived>, const Derived&, const Derived&>
    { return ThreeWayCompare<Derived> {}(lhs, rhs); }
};

}  // namespace urd
