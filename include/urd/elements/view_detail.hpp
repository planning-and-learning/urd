// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The machinery behind urd/elements/view_decl.hpp (the views). Only urd's own headers include it.

#pragma once

#include "urd/elements/concepts.hpp"
#include "urd/elements/data.hpp"
#include "urd/elements/flat_containers.hpp"
#include "urd/elements/index.hpp"
#include "urd/elements/keyed.hpp"
#include "urd/elements/less.hpp"
#include "urd/memory.hpp"

#include <algorithm>
#include <array>
#include <boost/mp11.hpp>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

namespace urd
{
// Declared in urd/elements/view_decl.hpp and urd/elements/index.hpp, where they are defined.
template<typename M>
struct resolution;

template<typename T, typename V>
struct view_mixin;

template<typename T, typename C, typename K>
class index_view;

template<typename M, typename C>
[[nodiscard]] decltype(auto) resolve(M&& member, const C& context);

/// The type resolve(member, context) gives for a member of type M.
template<typename M, typename C>
using resolved_t = std::remove_cvref_t<decltype(urd::resolve(std::declval<const M&>(), std::declval<const C&>()))>;

namespace detail
{
/// Calls f with each member cista serializes of a record (cista_members_t).
template<typename R, typename F>
void for_each_cista_member(R& record, F f)
{
    [&]<auto... Ms>(Members<Ms...>) { (f(record.*Ms), ...); }(cista_members_t<std::remove_const_t<R>> {});
}

/// Walks member (const or not, as member is) in member order, calling f with each slot f takes (std::invocable) and
/// not descending into it; any other slot is descended into where it is one of the flat containers a stored record
/// holds (a flat sequence Store, flat_variant, flat_optional, flat_pair) or a nested record, else skipped. An index f does not
/// take is skipped too (its own cista member, value, is no slot).
template<typename M, typename F>
void walk(M& member, F& f)
{
    using V = std::remove_const_t<M>;
    if constexpr (std::invocable<F&, M&>)
        f(member);
    else if constexpr (Key<V>)
        return;
    else if constexpr (FlatSequenceStore<V>)
        for (auto& element : member)
            walk(element, f);
    else if constexpr (FlatVariant<V>)
        member.apply([&](auto& alternative) { walk(alternative, f); });
    else if constexpr (FlatOptional<V>)
    {
        if (member.has_value())
            walk(*member, f);
    }
    else if constexpr (FlatPair<V>)
    {
        walk(member.first, f);
        walk(member.second, f);
    }
    else if constexpr (Serializable<V>)
        for_each_cista_member(member, [&](auto& nested) { walk(nested, f); });
}

/// A value written into one of its own type, in place: a value of fields (a plain value, data<T> with no index or child)
/// field by field, a flat sequence Store by assign (its buffer kept), anything else assigned. So a plain value that holds buffers
/// is written without a copy of itself (it may delete its copy, as a record that is not trivially copyable does).
template<typename M>
void assign_value(const M& value, M& into)
{
    if constexpr (HasFields<M>)
        for_each_field<M>([&]<typename F>() { detail::assign_value(value.*F::member, into.*F::member); });
    else if constexpr (FlatSequenceStore<M>)
        into.assign(value.begin(), value.end());
    else
        into = value;
}

/// What a record's view has where its record declares no mixin of its own (urd::DeclaresViewMixin).
struct no_view_mixin
{
};

/// The way to a view's record whole, for urd itself (member<>, map_children): private to the views, whose friend this
/// is. A view hands out its members resolved; its stored form, with indices where records are and the layout of its
/// fields, stays inside urd.
struct view_access
{
    /// What identifies a view's record: an index_view's key, any other view's record.
    template<typename V>
    [[nodiscard]] static decltype(auto) identity(const V& view) noexcept
    { return view.identity(); }

    /// The whole record: an index_view's in its context, where it hands it out (HandsOutRecordsBy: data<T>, or a plain
    /// T); a borrowed, owning or shared view's own (data<T>, builder<T, C>, or a plain T).
    template<typename V>
    [[nodiscard]] static const typename V::record_type& record(const V& view)
    { return view.record(); }

    /// An index_view's record, through the stored_ref its context hands out (a record held in place: record_ref).
    template<typename T, typename C, typename K>
    [[nodiscard]] static const record_form_t<T>& record(const index_view<T, C, K>& view)
    { return *view.record(); }

    /// A view's record in its stored form: an index_view's stored_ref (a record held in place, or a reader of a record
    /// laid out by its store: its fields read through urd::stored_field), any other view's record itself.
    template<typename T, typename C, typename K>
    [[nodiscard]] static stored_ref<T> stored(const index_view<T, C, K>& view)
    { return view.record(); }

    template<typename V>
    [[nodiscard]] static const typename V::record_type& stored(const V& view)
    { return view.record(); }
};

/// Whether a member of type M is written from a readout of type R (resolution<M>::stored).
template<typename M, typename R>
concept stores = requires(const R& readout) { resolution<M>::stored(readout); };

/// How many of the members Ts are written from a readout of type R.
template<typename R, typename... Ts>
inline constexpr std::size_t takers = (std::size_t { 0 } + ... + static_cast<std::size_t>(stores<Ts, R>));

/// Whether A is one of the types Ts (a variant's alternatives).
template<typename A, typename... Ts>
concept Alternative = (std::same_as<A, Ts> || ...);

/// The resolution of a variant V<Ts...> (resolution<V<Ts...>>), named, so that a variant of its own (a child) resolves
/// on it.
template<template<typename...> typename V, typename... Ts>
struct variant_resolution
{
    template<typename C>
    static auto of(const V<Ts...>& member, const C& context)
    {
        using resolved = std::variant<resolved_t<Ts, C>...>;
        if (member.index() >= sizeof...(Ts))
            throw std::bad_variant_access();
        return visit(
            [&context]<typename A>(const A& alternative)
            {
                constexpr auto at = boost::mp11::mp_find<boost::mp11::mp_list<Ts...>, A>::value;
                return resolved(std::in_place_index<at>, urd::resolve(alternative, context));
            },
            member);
    }

    /// Written from one of its alternatives, as it is; from a readout of one alternative, or from a variant of such
    /// readouts: each to its own alternative, else to the one alternative whose stored takes it, whichever its position
    /// (none or several is a compile error).
    template<typename R>
        requires(Alternative<R, Ts...> || variant_value<R> || detail::takers<R, Ts...> == 1)
    static V<Ts...> stored(const R& readout)
    {
        if constexpr (!Alternative<R, Ts...> && variant_value<R>)
            return visit([](const auto& alternative) { return stored_alternative(alternative); }, readout);
        else
            return stored_alternative(readout);
    }

private:
    template<typename A>
    static V<Ts...> stored_alternative(const A& alternative)
    {
        if constexpr (Alternative<A, Ts...>)
            return V<Ts...>(alternative);
        else
        {
            static_assert(detail::takers<A, Ts...> == 1, "urd::resolution<variant>::stored: exactly one alternative takes the readout");
            constexpr auto takes = std::array<bool, sizeof...(Ts)> { stores<Ts, A>... };
            using Target = boost::mp11::mp_at_c<boost::mp11::mp_list<Ts...>, static_cast<std::size_t>(std::ranges::find(takes, true) - takes.begin())>;
            return V<Ts...>(resolution<Target>::stored(alternative));
        }
    }
};

/// Whether a range's function names the context it reads through (*function.context: urd::resolver).
template<typename F>
concept NamesContext = requires(const F& function) { *function.context; };

/// Whether a context C has layers (layer()): a view through it is identified by its record and its layer.
template<typename C>
concept HasLayers = requires(const C& context) { context.layer(); };

/// Whether a context C makes its own view of a record of T (view(record)).
template<typename C, typename T>
concept ViewsRecords = requires(const C& context, const data<T>& record) { context.view(record); };

/// `f(context, x)` as a function of `x`: the state a function reads (a pointer, a pair), held beside a function that
/// captures nothing, so that both stay semiregular, as transformed_range's iterators need.
template<std::semiregular C, std::semiregular F>
struct with_context
{
    C context {};
    F function {};

    template<typename X>
    [[nodiscard]] decltype(auto) operator()(X&& x) const
    { return std::invoke(function, context, std::forward<X>(x)); }
};

/// What the four views share (V: the view; K: the key of its mixin): the context, a const C* the context must outlive;
/// the record, V's record() (private: urd reads it through detail::view_access); its members resolved through the
/// context, member<&T::m>() (an index_view reads its own, by its key where its context reads so); the mixin's
/// accessors; and the identity: what V identifies its record by (V's identity()) and the number of its context
/// (urd::layer), so that equal views are the same element wherever they were made.
template<typename V, typename T, typename C, typename K>
class view_base : public view_mixin<K, V>, public compared_by_identity<V>
{
public:
    using value_type = T;
    using context_type = C;

    [[nodiscard]] const C& context() const noexcept { return *m_context; }

    /// A member of the record, resolved in place through the context (urd::resolve): the record is held (borrowed,
    /// owning and shared views); an index_view reads its own (index_view::member).
    template<auto Member>
    [[nodiscard]] decltype(auto) member() const
    { return urd::resolve(view_access::record(static_cast<const V&>(*this)).*Member, *m_context); }

    /// The identity: what identifies the record, and the number of its context (layer()). Generic lambdas, the number's
    /// type given: naming the identity's type instantiates neither body, so C may be incomplete where the view is.
    using identifying_members =
        Members<[](const auto& v) -> decltype(auto) { return view_access::identity(v); }, [](const auto& v) -> std::size_t { return v.context().layer(); }>;

protected:
    explicit view_base(const C* context) noexcept : m_context(context) {}

private:
    const C* m_context;
};

template<typename M>
consteval bool holds_child();

/// Whether a type argument of a class template instance (an optional, a pair, a variant) holds a child.
template<template<typename...> typename V, typename... Ts>
consteval bool argument_holds_child(std::type_identity<V<Ts...>> /*instance*/)
{ return (detail::holds_child<Ts>() || ...); }

/// Any other type holds none (the more specialized overload above takes a class template instance).
template<typename M>
consteval bool argument_holds_child(std::type_identity<M> /*other*/)
{ return false; }

/// Whether a record's fields hold a child.
template<typename T>
consteval bool record_holds_child()
{
    if constexpr (HasFields<data<T>>)
        return []<typename... Fs>(Fields<Fs...> /*fields*/) { return (detail::holds_child<member_type_t<Fs::member>>() || ...); }(typename data<T>::fields {});
    else
        return false;
}

/// Whether a member of type M holds a child (urd::child: an index of a stored record), anywhere in it: itself, its
/// elements (a range), its alternatives or parts (an optional, a pair, a variant), or the fields of a record held in it.
template<typename M>
consteval bool holds_child()
{
    if constexpr (Key<M>)
        return stored_record<typename M::element_type>;
    else if constexpr (Record<M>)
        return detail::record_holds_child<kind_of_t<M>>();
    else if constexpr (std::ranges::range<M>)
        return detail::holds_child<std::remove_cvref_t<std::ranges::range_value_t<M>>>();
    else
        return detail::argument_holds_child(std::type_identity<M> {});
}

/// A stand-in view, to ask which mixin a record's views get.
struct any_view
{
};

/// The context a value (a record with no index) is viewed through: of the layers owning the children it holds (every
/// key of a kind the context resolves, at any depth of its members: detail::walk, into the context's own type), the one
/// made last, which reaches the others (a layer's number exceeds its parent's); the context it is read through where it
/// holds none, or where that context has no layers. The same value read through any layer above is thus one view (a
/// view is identified by its record and its context's layer).
template<typename T, typename C>
[[nodiscard]] const C* value_context(const data<T>& record, const C& context)
{
    if constexpr (HasLayers<C>)
    {
        const C* owner = nullptr;
        auto visit = [&]<Key K>(const K& key)
            requires requires { context.view(key); }
        {
            const auto& child = context.view(key).context();
            if constexpr (std::same_as<std::remove_cvref_t<decltype(child)>, C>)
            {
                if (owner == nullptr || child.layer() > owner->layer())
                    owner = &child;
            }
        };
        for_each_cista_member(record, [&](const auto& member) { walk(member, visit); });
        if (owner != nullptr)
            return owner;
        else
            return &context;
    }
    else
        return &context;
}

/// A readout written as a member of type M: M's own rule, the inverse of how M is read (resolution<M>::stored). A view
/// of an element gives its index, a range of readouts M's list of them, an optional or a variant of readouts M's
/// optional or variant (each alternative to the one of M's that takes it), a pair its members; a plain value only an M
/// itself, without conversion. A readout M does not take is a compile error naming M.
template<typename M, typename R>
    requires stores<M, R>
[[nodiscard]] M as_member(const R& readout)
{ return resolution<M>::stored(readout); }

/// Writes a readout into a member as the member's type stores it (detail::as_member); a value of its own type in place.
template<typename M, typename R>
    requires stores<M, R>
void store(M& member, const R& readout)
{
    if constexpr (std::same_as<M, R>)
        detail::assign_value(readout, member);  // a value of its own type, written in place (no copy of it)
    else
        member = resolution<M>::stored(readout);
}
}  // namespace detail
}  // namespace urd
