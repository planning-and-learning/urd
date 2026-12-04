// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once
// urd::clone: a deep copy of a builder (or a record), its children with it; urd::clone_into: the same copy into an
// existing one, reusing what it holds. A child's builder is owned by its handle (a std::unique_ptr); clone copies it
// into a slot of its own of the same pool, and the builder's other members as they are. A child's copy constructor and
// copy assignment are these (urd/elements/child.hpp), so a builder is copied as its members are: assigned, it copies
// into what it holds, allocating nothing once it has grown and its pools have slots.
#include "urd/elements/child.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/flat.hpp"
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
    if constexpr (StdVector<V> || FlatVector<V>)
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
}  // namespace detail

/// Whether a V is copied as it is (detail::copied): what clone copies; anything else it clones member by member.
template<typename V>
concept CopiedAsIs = detail::copied<V>();

/// A view of a record held outside it (a borrowed view: valid while its record is), as a view owning a clone of that
/// record: kept beyond it, read through the same context.
template<typename T, typename C, typename R>
owning_view<T, C, R> clone(const borrowed_view<T, C, R>& view);

namespace detail
{
/// clone's walk: a value that is copied as it is (CopiedAsIs: an interned child, a key, a builder or a record of copyable
/// members) copied; a handle the copy `draw` makes of it (a function of the handle); a builder or a record that is not,
/// field by field (its index as it is); std's and the flat containers of what is not, element by element; a variant (a
/// child: its form kept) its alternative cloned.
template<typename V, typename Draw>
V clone_walk(const V& value, const Draw& draw)
{
    if constexpr (Handle<V>)
        return draw(value);
    else if constexpr (CopiedAsIs<V>)
        return value;
    else if constexpr (Record<V> || Builder<V>)
    {
        auto result = V();
        if constexpr (HoldsIndex<V>)
            result.index = value.index;
        for_each_field<V>([&]<typename F>() { result.*F::member = detail::clone_walk(value.*F::member, draw); });
        return result;
    }
    else if constexpr (StdVector<V> || FlatVector<V>)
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

/// A deep copy (detail::clone_walk), each child's builder copied into a slot of its own of the same pool (urd::clone
/// of its handle).
template<typename V>
V clone(const V& value)
{ return detail::clone_walk(value, [](const auto& held) { return urd::clone(held); }); }

/// A handle's builder copied into the one `into` holds (in place: urd::clone_into), or, where `into` holds none, a clone
/// of it drawn from the source's Store (urd::clone); none where `from` holds none (`into`'s builder back to its Store).
template<typename R>
void clone_into(const handle<R>& from, handle<R>& into);

/// A deep copy of `from` into `into`, reusing what `into` holds: as clone copies (CopiedAsIs: assigned, a container's
/// capacity kept), a record or a builder field by field (its index as it is), a container element by element (those
/// `into` has copied into in place, the rest cloned, its surplus erased: a builder back to its Store), an optional or
/// a variant into the value it holds where it is of the same alternative (cloned otherwise). Where `into` has grown to
/// `from`'s shape and its builders come from Stores of slots, copying allocates nothing.
template<typename V>
void clone_into(const V& from, V& into)
{
    if constexpr (CopiedAsIs<V>)
        into = from;
    else if constexpr (Record<V> || Builder<V>)
    {
        if constexpr (HoldsIndex<V>)
            into.index = from.index;
        for_each_field<V>([&]<typename F>() { urd::clone_into(from.*F::member, into.*F::member); });
    }
    else if constexpr (detail::StdVector<V> || FlatVector<V>)
    {
        const auto kept = std::min(from.size(), into.size());
        for (std::size_t i = 0; i < kept; ++i)
            urd::clone_into(from[i], into[i]);
        if (into.size() > from.size())
            into.erase(into.begin() + static_cast<std::ptrdiff_t>(from.size()), into.end());
        for (std::size_t i = kept; i < from.size(); ++i)
            into.emplace_back(urd::clone(from[i]));
    }
    else if constexpr (detail::StdOptional<V> || FlatOptional<V>)
    {
        if (!from.has_value())
            into = V();
        else if (into.has_value())
            urd::clone_into(*from, *into);
        else
            into = V(urd::clone(*from));
    }
    else if constexpr (pair_value<V>)
    {
        urd::clone_into(from.first, into.first);
        urd::clone_into(from.second, into.second);
    }
    else if constexpr (detail::StdVariant<V>)
        std::visit(
            [&]<typename A>(const A& alternative)
            {
                if (auto* same = std::get_if<A>(&into); same != nullptr)
                    urd::clone_into(alternative, *same);
                else
                    into = V(std::in_place_type<A>, urd::clone(alternative));
            },
            from);
    else if constexpr (FlatVariant<V>)
        into = urd::clone(from);
    else
        static_assert(false, "urd::clone_into: a value is copied as it is, or copied member by member (a record, a builder, a container, a handle)");
}

template<typename R>
void clone_into(const handle<R>& from, handle<R>& into)
{
    if (from == nullptr)
        into.reset();
    else if (into != nullptr)
        urd::clone_into(*from, *into);
    else
        into = urd::clone(from);
}

/// A record held by its handle: a clone of it in a slot of its own of the same Store (or on the heap, where it is
/// owned: urd::make_owned). Declared beside the handle (urd/elements/handle.hpp).
template<typename R>
handle<R> clone(const handle<R>& held)
{
    // An empty handle (a builder-only kind's child, not filled yet) copies as an empty one.
    if (held == nullptr)
        return {};
    const auto& release = held.get_deleter();
    if (release.acquire == nullptr)
        throw std::logic_error("urd::clone: a handle of a Store of keyed slots is not cloned (its slot is drawn under a key)");
    auto slot = std::uint64_t { 0 };
    auto* record = static_cast<R*>(release.acquire(release.store, slot));
    auto result = handle<R>(record, urd::release { release.store, slot, release.give_back, release.acquire });
    urd::clone_into(*held, *result);  // into the slot's record: its buffers kept
    return result;
}

/// A deep copy whose builders are drawn from `storage` (a storage that checks out builders of their kinds: another
/// context's pools of the same type), not from the pools the source's come from: what moves a builder to pools that outlive the source's (a worker's result kept by its caller). A built
/// child of a kind the storage does not pool is std::invalid_argument (an empty one stays empty). Everything else as
/// clone copies it.
template<typename T, typename C, typename Storage>
handle<builder<T, C>> clone(const handle<builder<T, C>>& held, Storage& storage);

template<typename V, typename Storage>
V clone(const V& value, Storage& storage)
{ return detail::clone_walk(value, [&](const auto& held) { return urd::clone(held, storage); }); }

template<typename T, typename C, typename Storage>
handle<builder<T, C>> clone(const handle<builder<T, C>>& held, Storage& storage)
{
    if (held == nullptr)
        return {};
    if constexpr (ChecksOutBuilders<Storage, T, C>)
    {
        auto result = storage.template checkout<T>();
        *result = urd::clone(*held, storage);
        return result;
    }
    else
        throw std::invalid_argument("urd::clone: a built child of a kind the storage does not pool (it would stay in the source's pool)");
}

template<typename T, typename C, typename R>
owning_view<T, C, R> clone(const borrowed_view<T, C, R>& view)
{ return owning_view<T, C, R>(urd::clone(urd::record(view)), &view.context()); }

}  // namespace urd
