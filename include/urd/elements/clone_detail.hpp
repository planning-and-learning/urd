// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The machinery behind urd/elements/clone.hpp. Only urd's own headers include it.

#pragma once

#include "urd/elements/child.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/flat_containers.hpp"
#include "urd/elements/handle.hpp"
#include "urd/elements/view.hpp"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace urd
{
namespace detail
{
template<typename V>
consteval bool copied();

template<typename R>
consteval bool fields_copied()
{
    return []<typename... Fs>(Fields<Fs...> /*fields*/) { return (detail::copied<member_type_t<Fs::member>>() && ...); }(R::fields());
}

template<template<typename...> typename W, typename... As>
consteval bool alternatives_copied(std::type_identity<W<As...>> /*variant*/)
{ return (detail::copied<As>() && ...); }

/// Whether a V is copied as it is: it is copyable, and so is everything it holds (a std or a flat vector reports itself
/// copyable whatever its elements; a builder or a record is copied as its fields are).
template<typename V>
consteval bool copied()
{
    if constexpr (SequenceStore<V> || FlatSequenceStore<V>)
        return detail::copied<typename V::value_type>();
    else if constexpr (StdOptional<V> || FlatOptional<V>)
        return detail::copied<std::remove_cvref_t<decltype(*std::declval<const V&>())>>();
    else if constexpr (pair_value<V>)
        return detail::copied<typename V::first_type>() && detail::copied<typename V::second_type>();
    else if constexpr (Child<V>)
        return detail::alternatives_copied(std::type_identity<typename V::variant_type> {});  // its forms, not its arguments
    else if constexpr (StdVariant<V> || FlatVariant<V>)
        return detail::alternatives_copied(std::type_identity<V> {});
    else if constexpr (Record<V> || Builder<V>)
        return std::copy_constructible<V> && detail::fields_copied<V>();
    else
        return std::copy_constructible<V>;
}

/// clone's walk: a value that is copied as it is (copied: an interned child, a key, a builder or a record of copyable
/// members) copied; a handle the copy `draw` makes of it (a function of the handle); a builder or a record that is not,
/// field by field (its index as it is); sequence Stores and the flat containers of what is not, element by element; a variant (a
/// child: its form kept) its alternative cloned.
template<typename V, typename Draw>
V clone_walk(const V& value, const Draw& draw)
{
    if constexpr (Handle<V>)
        return draw(value);
    else if constexpr (detail::copied<V>())
        return value;
    else if constexpr (Record<V> || Builder<V>)
    {
        auto result = V();
        if constexpr (HoldsIndex<V>)
            result.index = value.index;
        for_each_field<V>([&]<typename F>() { result.*F::member = detail::clone_walk(value.*F::member, draw); });
        return result;
    }
    else if constexpr (SequenceStore<V> || FlatSequenceStore<V>)
    {
        auto result = V();
        result.reserve(value.size());
        for (const auto& element : value)
            result.emplace_back(detail::clone_walk(element, draw));
        return result;
    }
    else if constexpr (StdOptional<V> || FlatOptional<V>)
    {
        if (!value.has_value())
            return V();
        return V(detail::clone_walk(*value, draw));
    }
    else if constexpr (pair_value<V>)
        return V { detail::clone_walk(value.first, draw), detail::clone_walk(value.second, draw) };
    else if constexpr (StdVariant<V>)
        return std::visit([&]<typename A>(const A& alternative) { return V(std::in_place_type<A>, detail::clone_walk(alternative, draw)); }, value);
    else if constexpr (FlatVariant<V>)
        return value.apply([&](const auto& alternative) { return V(detail::clone_walk(alternative, draw)); });
    else
        static_assert(false, "urd::clone: a value is copied as it is, or cloned member by member (a record, a builder, a container, a handle)");
}
}  // namespace detail
}  // namespace urd
