// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// Writing a builder's fields (urd::assign, urd::append, urd::fill): each from what its type takes, in place, keeping what
// it holds (its elements, their buffers and handles).

#pragma once

#include "urd/elements/child.hpp"
#include "urd/elements/clone.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/flat_containers.hpp"

#include <boost/mp11/algorithm.hpp>
#include <boost/mp11/list.hpp>
#include <cista/containers/variant.h>
#include <concepts>
#include <cstddef>
#include <optional>
#include <ranges>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace urd
{

/// How a builder's field of type B is written from an S where neither its operator= nor urd's containers say it (a
/// library's own type: a dense set from the words a record holds). Specialized with `static void assign(B& into,
/// const S& source)`; urd::assign takes it before anything else.
template<typename B, typename S>
struct assignment
{
};

/// Whether B is written from S by a library's assignment (urd::assignment).
template<typename B, typename S>
concept AssignedByLibrary = requires(B& into, const S& source) { assignment<B, S>::assign(into, source); };

namespace detail
{
template<typename B, typename S>
consteval bool assigns();

/// Whether a builder's fields are each written from the record's of the same position (assigns).
template<typename B, typename R>
consteval bool fields_assign()
{
    return []<typename... Bs, typename... Ds>(Fields<Bs...> /*builder*/, Fields<Ds...> /*record*/)
    {
        if constexpr (sizeof...(Bs) != sizeof...(Ds))
            return false;
        else
            return (detail::assigns<member_type_t<Bs::member>, member_type_t<Ds::member>>() && ...);
    }(B::fields(), R::fields());
}

/// Whether each alternative of a variant source S is written into one of B's alternatives Es.
template<typename S, typename... Es>
consteval bool alternatives_assign(std::type_identity<std::variant<Es...>> /*target*/)
{
    // For each alternative A of the source: one of the target's takes it.
    const auto taken = []<typename A>(std::type_identity<A> /*alternative*/) { return (detail::assigns<Es, A>() || ...); };
    return []<typename... As>(auto taken_by, boost::mp11::mp_list<As...> /*source*/) { return (taken_by(std::type_identity<As> {}) && ...); }(
        taken, boost::mp11::mp_rename<S, boost::mp11::mp_list> {});
}

/// Whether S is written alternative by alternative, at the same position, into the variant B (a flat_variant or a
/// std::variant of the same number of alternatives, each written into B's of its position).
template<typename B, typename S>
consteval bool positional_variant()
{
    if constexpr (!(FlatVariant<S> || (StdVariant<S> && !Child<S>)))
        return false;
    else if constexpr (std::variant_size_v<B> != boost::mp11::mp_size<boost::mp11::mp_rename<S, boost::mp11::mp_list>>::value)
        return false;
    else
        return []<typename... Bs, typename... Ss>(boost::mp11::mp_list<Bs...> /*target*/, boost::mp11::mp_list<Ss...> /*source*/)
        { return (detail::assigns<Bs, Ss>() && ...); }(boost::mp11::mp_rename<B, boost::mp11::mp_list> {}, boost::mp11::mp_rename<S, boost::mp11::mp_list> {});
}

/// The first alternative of the variant B that an S is written into.
template<typename B, typename S>
consteval std::size_t taking_alternative()
{
    return []<typename... Bs>(boost::mp11::mp_list<Bs...> /*target*/)
    {
        constexpr bool takes[] = { detail::assigns<Bs, S>()... };
        for (std::size_t i = 0; i < sizeof...(Bs); ++i)
            if (takes[i])
                return i;
        return sizeof...(Bs);
    }(boost::mp11::mp_rename<B, boost::mp11::mp_list> {});
}

/// Whether urd::assign writes an S into a B (see there).
template<typename B, typename S>
consteval bool assigns()
{
    if constexpr (AssignedByLibrary<B, S>)
        return true;
    else if constexpr (std::same_as<B, S>)
        return std::is_copy_assignable_v<B> || HasFields<B>;  // a value with fields is copied field by field (assign_value)
    else if constexpr (Child<B>)
    {
        if constexpr (Child<S>)
            return std::same_as<typename B::kind_type, typename S::kind_type> && std::same_as<typename B::key_type, typename S::key_type>;
        else
            return requires(B& target, const S& source) { target = source; };
    }
    else if constexpr (Builder<B> && Record<S>)
    {
        if constexpr (std::same_as<kind_of_t<B>, kind_of_t<S>>)
            return detail::fields_assign<B, S>();
        else
            return false;
    }
    else if constexpr (StdVector<B>)
    {
        if constexpr (std::ranges::input_range<S>)
            return detail::assigns<typename B::value_type, std::ranges::range_value_t<S>>();
        else
            return false;
    }
    else if constexpr (StdOptional<B>)
    {
        if constexpr (optional_value<S>)
            return detail::assigns<typename B::value_type, std::remove_cvref_t<decltype(*std::declval<const S&>())>>();
        else
            return detail::assigns<typename B::value_type, S>();
    }
    else if constexpr (pair_value<B>)
    {
        if constexpr (pair_value<S>)
            return detail::assigns<typename B::first_type, typename S::first_type>() && detail::assigns<typename B::second_type, typename S::second_type>();
        else
            return false;
    }
    else if constexpr (StdVariant<B>)
    {
        if constexpr (detail::positional_variant<B, S>())
            return true;
        else if constexpr ((FlatVariant<S> || StdVariant<S>) && !Child<S>)
            return detail::alternatives_assign<S>(std::type_identity<boost::mp11::mp_rename<B, std::variant>> {});
        else
            return detail::taking_alternative<B, S>() < std::variant_size_v<B>;
    }
    else
        return requires(B& target, const S& source) { target = source; };
}
}  // namespace detail

/// Whether urd::assign writes an S into a B.
template<typename B, typename S>
concept Assigns = detail::assigns<B, S>();

/// Writes `source` into `into` in place, as a builder's field takes it, keeping what `into` holds where it can (its
/// elements, their buffers and handles: nothing is allocated once it has grown):
/// - as a library's assignment writes it, where one is specialized (urd::assignment);
/// - a value of its own type: copied in place (a child into its own record, urd::clone_into; a value with fields field by
///   field, assign_value: a move-only record too);
/// - a child: as it is assigned (a key; the view of an interned record, or an insert's result: its key; a handle);
/// - a builder from its record: field by field, each from the record's of the same position;
/// - a std::vector from a range of what an element takes (a record's flat container, a list of keys or views), element
///   by element in place, its surplus erased;
/// - a std::optional from an optional of what its element takes (none: none), or from what its element takes;
/// - a std::pair from a pair, part by part;
/// - a std::variant from a variant of as many alternatives (a record's flat_variant), at the same position (kept where
///   it holds that alternative already); from another variant, the alternative it holds as one source; from anything
///   else, into the first alternative that takes it;
/// - anything else as its operator= takes it.
namespace detail
{
/// The key map of urd::assign: a child is written its key as it is.
struct key_as_it_is
{
    template<typename K>
    const K& operator()(const K& key) const noexcept
    { return key; }
};

/// urd::assign, each key a child is written passed through `map` first (map(key): what the child takes, a key or a view;
/// build_from maps a record's keys to the views they name). A child of the same type is copied (urd::clone_into) where
/// keys are written as they are; else, as of another context, it is written its key (std::bad_variant_access where it
/// holds a builder: that is its holder's).
template<typename B, typename S, typename Map>
void assign_mapped(B& into, const S& source, Map& map)
{
    if constexpr (AssignedByLibrary<B, S>)
        assignment<B, S>::assign(into, source);
    else if constexpr (std::same_as<B, S>)
    {
        if constexpr (Child<B> && std::same_as<Map, key_as_it_is>)
            urd::clone_into(source, into);
        else if constexpr (Child<B>)
            detail::assign_mapped(into, std::get<typename B::key_type>(source), map);  // its key, mapped: a builder is its holder's
        else
            detail::assign_value(source, into);  // in place: a value with fields field by field, its buffers kept
    }
    else if constexpr (Child<B>)
    {
        if constexpr (std::same_as<S, typename B::key_type>)
        {
            if (source == S {})
                into = B {};
            else
                into = map(source);
        }
        else if constexpr (Child<S>)
            detail::assign_mapped(into, std::get<typename S::key_type>(source), map);  // another context's child of the kind: its key
        else
            into = source;
    }
    else if constexpr (Builder<B> && Record<S>)
    {
        if constexpr (SelfIndexed<kind_of_t<S>> && HoldsIndex<B>)
            into.index = source.index;
        [&]<typename... Bs, typename... Ds>(Fields<Bs...> /*builder*/, Fields<Ds...> /*record*/)
        { (detail::assign_mapped(into.*Bs::member, source.*Ds::member, map), ...); }(B::fields(), S::fields());
    }
    else if constexpr (detail::StdVector<B>)
    {
        auto size = std::size_t { 0 };
        for (const auto& element : source)
        {
            if (size == into.size())
                into.emplace_back();
            detail::assign_mapped(into[size++], element, map);
        }
        into.erase(into.begin() + static_cast<std::ptrdiff_t>(size), into.end());
    }
    else if constexpr (detail::StdOptional<B>)
    {
        if constexpr (optional_value<S>)
        {
            if (!source.has_value())
            {
                into.reset();
                return;
            }
            if (!into.has_value())
                into.emplace();
            detail::assign_mapped(*into, *source, map);
        }
        else
        {
            if (!into.has_value())
                into.emplace();
            detail::assign_mapped(*into, source, map);
        }
    }
    else if constexpr (pair_value<B>)
    {
        detail::assign_mapped(into.first, source.first, map);
        detail::assign_mapped(into.second, source.second, map);
    }
    else if constexpr (detail::StdVariant<B>)
    {
        if constexpr (detail::positional_variant<B, S>())
        {
            const auto write = [&]<std::size_t I>(std::integral_constant<std::size_t, I> /*at*/)
            {
                if (into.index() != I)
                    into.template emplace<I>();
                if constexpr (FlatVariant<S>)
                    detail::assign_mapped(std::get<I>(into), cista::get<I>(source), map);
                else
                    detail::assign_mapped(std::get<I>(into), std::get<I>(source), map);
            };
            [&]<std::size_t... I>(std::index_sequence<I...> /*alternatives*/)
            { static_cast<void>(((source.index() == I && (write(std::integral_constant<std::size_t, I> {}), true)) || ...)); }(
                std::make_index_sequence<std::variant_size_v<B>> {});
        }
        else if constexpr ((FlatVariant<S> || detail::StdVariant<S>) && !Child<S>)
            visit([&](const auto& alternative) { detail::assign_mapped(into, alternative, map); }, source);
        else
        {
            constexpr auto at = detail::taking_alternative<B, S>();
            if (into.index() != at)
                into.template emplace<at>();
            detail::assign_mapped(std::get<at>(into), source, map);
        }
    }
    else
        into = source;
}
}  // namespace detail

template<typename B, typename S>
    requires Assigns<B, S>
void assign(B& into, const S& source)
{
    auto map = detail::key_as_it_is {};
    detail::assign_mapped(into, source, map);
}

/// Appends to a builder's list an element written from `source`, as urd::assign writes it into a new element (a view, a
/// key, a builder, a value of its own type).
template<detail::StdVector List, typename S>
    requires Assigns<std::ranges::range_value_t<List>, S>
void append(List& into, const S& source)
{ urd::assign(into.emplace_back(), source); }

/// Fills the builder `into` from the record `value` (urd::assign: each field from the record's of the same position).
template<typename T, typename C>
    requires(!PlainValue<T> && Assigns<builder<T, C>, data<T>>)
void fill(builder<T, C>& into, const data<T>& value)
{ urd::assign(into, value); }

namespace detail
{
template<typename B, typename T>
inline constexpr bool child_of_kind = false;
template<typename U, typename C, typename K, typename T>
inline constexpr bool child_of_kind<basic_child<U, C, K>, T> = std::same_as<U, T>;

/// Whether an alternative is a child of kind T (child_of_kind), as boost::mp11 asks it.
template<typename T>
struct is_child_of_kind
{
    template<typename B>
    using fn = std::bool_constant<child_of_kind<B, T>>;
};
}  // namespace detail

/// The builder of the alternative of kind T a variant field holds, to fill: the one it holds where it holds T built,
/// else, the field switched to that alternative, one from `source` (as builder_of a child takes it: a maker, a pool,
/// or a storage that checks out builders of T).
template<typename T, typename... Bs, typename Source>
decltype(auto) builder_of(std::variant<Bs...>& held, Source&& source)
{
    constexpr auto at = boost::mp11::mp_find_if_q<boost::mp11::mp_list<Bs...>, detail::is_child_of_kind<T>>::value;
    static_assert(at < sizeof...(Bs), "urd::builder_of: no alternative of the variant field is a child of kind T.");
    if (held.index() != at)
        held.template emplace<at>();
    return urd::builder_of(std::get<at>(held), std::forward<Source>(source));
}

}  // namespace urd
