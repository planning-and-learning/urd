// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The machinery behind urd/elements/children.hpp. Only urd's own headers include it.

#pragma once

#include "urd/elements/assign.hpp"
#include "urd/elements/children_concepts.hpp"
#include "urd/elements/child.hpp"
#include "urd/elements/clone.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/flat_containers.hpp"
#include "urd/elements/index.hpp"
#include "urd/elements/keyed.hpp"
#include "urd/elements/view.hpp"
#include "urd/elements/walk_detail.hpp"
#include "urd/traits.hpp"

#include <boost/mp11/algorithm.hpp>
#include <boost/mp11/bind.hpp>
#include <concepts>
#include <cstddef>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <tuple>
#include <initializer_list>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace urd
{
namespace detail
{
/// Whether a slot of type S is a child of a walk through context C: a key of a kind C holds itself, its view read
/// through C (child_context: not a kind of a repository C nests, nor of another).
template<typename S, typename C>
concept child_of = Key<std::remove_const_t<S>> && ViewsKeys<C, std::remove_const_t<S>>
                   && std::same_as<child_context_t<std::remove_const_t<S>, C>, C>;

/// Whether members M and N are the same member (of the same type, the same pointer).
template<auto M, auto N>
consteval bool same_member() noexcept
{
    if constexpr (std::same_as<decltype(M), decltype(N)>)
        return M == N;
    else
        return false;
}

/// Whether member M is one of the members Ms.
template<auto M, auto... Ms>
consteval bool is_member_of(Members<Ms...> /*members*/) noexcept
{ return (detail::same_member<M, Ms>() || ...); }

/// Whether every member Ms is the member of one of the fields Fs.
template<auto... Ms, typename... Fs>
consteval bool members_are_fields(Members<Ms...> /*members*/, Fields<Fs...> /*fields*/) noexcept
{ return (detail::is_member_of<Ms>(Members<Fs::member...> {}) && ...); }

/// Whether a field F of a record D is one a lookup writes: one that identifies D (identifying_members_of) or one a known
/// part of its key is read from (urd::key_part).
template<typename D, typename F>
consteval bool is_lookup_field() noexcept
{ return F::template promises<urd::key_part> || detail::is_member_of<F::member>(urd::identifying_members_of<D>()); }

/// Whether a lookup of D writes a field of type key<P> (is_lookup_field), which a known part P of its key is read from.
template<typename D, typename P, typename... Fs>
consteval bool writes_part(Fields<Fs...> /*fields*/) noexcept
{ return ((detail::is_lookup_field<D, Fs>() && std::same_as<std::remove_cv_t<member_type_t<Fs::member>>, key<P>>) || ...); }

/// Whether a lookup of D writes a field for each known part Ps of its key (all but its last, which the store writes).
template<typename D, typename... Ps>
consteval bool writes_known_parts(boost::mp11::mp_list<Ps...> /*known*/) noexcept
{ return (detail::writes_part<D, Ps>(D::fields()) && ...); }

/// The known parts of T's key: all but the last.
template<typename T>
using known_parts_of = boost::mp11::mp_pop_back<boost::mp11::mp_rename<key_t<T>, boost::mp11::mp_list>>;

/// A builder's fields that a lookup writes (is_lookup_field) written into its record's, in step (detail::write); the
/// others emptied (empty_member: their buffers kept), so that the scratch record holds nothing of an earlier one.
template<typename... Ds, typename... Bs, typename D, typename B, typename F>
void assign_lookup_fields(Fields<Ds...> /*record*/, Fields<Bs...> /*built*/, D& target, B& source, F& f)
{
    static_assert(sizeof...(Ds) == sizeof...(Bs), "urd::map_lookup_children: a builder has its record's fields");
    static_assert(((Ds::name == Bs::name) && ...), "urd::map_lookup_children: a builder's fields are its record's, in order");
    (
        [&]
        {
            if constexpr (detail::is_lookup_field<D, Ds>())
                write(target.*Ds::member, source.*Bs::member, f, writes {});
            else
                urd::empty_member(target.*Ds::member);
        }(),
        ...);
}

/// f(context.view(child)) for each child of the field Member of a record in its stored form S (urd::stored_field: in
/// place for a record held whole, by value from a record laid out by its store): its children (detail::child_of), or, for a
/// member whose elements are children by their position (element_children), each element that is one where the context
/// resolves its kind.
template<auto Member, typename S, typename C, typename F>
void visit_field_children(const S& stored, const C& context, F& f)
{
    decltype(auto) member = stored_field<Member, S>::read(stored);
    if constexpr (HasElementChildren<Member>)
    {
        using Children = element_children<Member>;
        if constexpr (ViewsKeys<C, typename Children::child_type>)
        {
            auto position = std::size_t { 0 };
            for (const auto element : member)
            {
                if (Children::is_child(stored, context, position))
                    f(context.view(Children::child(element)));
                ++position;
            }
        }
        else
            return;  // a context that resolves no child of the kind names none
    }
    else
    {
        auto visit = [&]<typename X>(X& child)
            requires detail::child_of<std::remove_const_t<X>, C> { f(context.view(child)); };
        detail::walk(member, visit);
    }
}

/// The field Member of scratch, its children replaced by what f(context.view(child)) reads (detail::store); an element
/// that is a child by its position (element_children) by the key f gives for its view.
template<auto Member, typename R, typename S, typename C, typename F>
void map_field_children(R& scratch, const S& source, const C& context, F& f)
{
    auto& member = scratch.*Member;
    if constexpr (HasElementChildren<Member>)
    {
        using Children = element_children<Member>;
        using Child = typename Children::child_type;
        if constexpr (ViewsKeys<C, Child>)
        {
            for (std::size_t position = 0; position < member.size(); ++position)
                if (Children::is_child(source, context, position))
                    member[position] = Children::element(resolution<Child>::stored(f(context.view(Children::child(member[position])))));
        }
        else
            return;  // a context that resolves no child of the kind names none
    }
    else
    {
        auto replace = [&]<typename X>(X& child)
            requires detail::child_of<X, C> { detail::store(child, f(context.view(child))); };
        detail::walk(member, replace);
    }
}

/// scratch's fields from a record of T in its stored form S (urd::stored_field), all but its own handle, each written
/// in place (detail::assign_value), so a scratch reused across calls allocates only where a field grows.
template<typename T, typename R, typename S>
void assign_fields_from(R& scratch, const S& source)
{
    [&]<typename... Ds>(Fields<Ds...> /*record*/)
    {
        (
            [&]
            {
                decltype(auto) value = stored_field<Ds::member, S>::read(source);
                auto& target = scratch.*Ds::member;
                if constexpr (std::same_as<std::remove_cvref_t<decltype(value)>, std::remove_cvref_t<decltype(target)>>)
                    detail::assign_value(value, target);
                else if constexpr (FlatVector<std::remove_cvref_t<decltype(target)>>)
                    target.set(std::ranges::begin(value), std::ranges::end(value));  // a range read out of a record laid out by its store
                else
                    target = value;
            }(),
            ...);
    }(data<T>::fields());
}

[[noreturn]] inline missing_key child_not_interned() { throw std::invalid_argument("urd::child_record: a built child's own children are interned first"); }
}  // namespace detail
}  // namespace urd
