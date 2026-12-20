// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The machinery behind urd/elements/pack.hpp. Only urd's own headers include it.

#pragma once

#include "urd/elements/assign.hpp"
#include "urd/elements/child.hpp"
#include "urd/elements/children.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/data.hpp"
#include "urd/elements/view_decl.hpp"

#include <boost/mp11/algorithm.hpp>
#include <boost/mp11/list.hpp>
#include <concepts>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <variant>

namespace urd::detail
{
/// Whether a builder's field of type B holds a key of a stored kind as it is, at any depth (its sequence Stores, optionals, pairs and variants): a
/// builder holds such a key as a child (urd::child), which takes the key or a builder, never as a plain key.
template<typename B>
consteval bool holds_stored_key()
{
    if constexpr (Key<B>)
        return stored_record<typename B::element_type>;
    // A child is a variant too: it holds a key as a child, never plainly, so it stops here, before the variants.
    else if constexpr (Child<B>)
        return false;  // NOLINT(bugprone-branch-clone): it stops here, before the variants, as the last branch stops any other type
    else if constexpr (SequenceStore<B> || StdOptional<B>)
        return detail::holds_stored_key<typename B::value_type>();
    else if constexpr (pair_value<B>)
        return detail::holds_stored_key<typename B::first_type>() || detail::holds_stored_key<typename B::second_type>();
    else if constexpr (StdVariant<B>)
        return []<typename... As>(boost::mp11::mp_list<As...> /*alternatives*/)
        { return (detail::holds_stored_key<As>() || ...); }(boost::mp11::mp_rename<B, boost::mp11::mp_list> {});
    else
        return false;
}

template<typename U, typename C, typename D, typename Cx, typename F>
    requires(!Builder<D>)
void build_fields_of(builder<U, C>& target, const D& source, const Cx& context, F& f);
template<typename U, typename C, typename D, typename Cx, typename F>
void build_fields_of(builder<U, C>& target, const builder<U, D>& source, const Cx& context, F& f);

/// A builder's member from a record's member Member, read through the source's member SourceMember of its form D
/// (urd::stored_field: in place for a record held whole or a builder, by value from a record laid out by its store;
/// a builder's member is the record's of the same position): a member whose elements are children
/// or plain values by their position (HasElementChildren) element by element, a child as f gives for its view, a plain
/// value as it is; any other member as urd::assign writes it, each key mapped to the view f gives for it.
template<auto Member, auto SourceMember, typename BM, typename D, typename Cx, typename F>
void build_field(BM& target, const D& source, const Cx& context, F& f)
{
    decltype(auto) member = stored_field<SourceMember, D>::read(source);
    if constexpr (HasElementChildren<Member>)
    {
        using Children = element_children<Member>;
        using Child = typename Children::child_type;
        target.clear();
        auto position = std::size_t { 0 };
        for (const auto element : member)
        {
            if constexpr (ViewsKeys<Cx, Child>)
            {
                if (Children::is_child(source, context, position))
                    target.push_back(Children::element(resolution<Child>::stored(f(context.view(Children::child(element))))));
                else
                    target.push_back(element);
            }
            else
                target.push_back(element);  // a context that resolves no child of the kind names none: every element is plain
            ++position;
        }
    }
    else
    {
        auto map = [&context, &f](const auto& key) { return f(context.view(key)); };
        write(target, member, map, writes {});
    }
}

/// A builder's fields from a source's of the same record, each by build_field; where WritesLookupFields is false, only
/// those a lookup does not write (is_lookup_field), the others left as they are.
template<bool WritesLookupFields, typename... Bs, typename... Ds, typename... Ss, typename B, typename D, typename Cx, typename F>
void build_fields(Fields<Bs...> /*built*/, Fields<Ds...> /*record*/, Fields<Ss...> /*source*/, B& target, const D& source, const Cx& context, F& f)
{
    static_assert(sizeof...(Bs) == sizeof...(Ds) && sizeof...(Ss) == sizeof...(Ds), "urd::build_from: a builder has its record's fields");
    static_assert(((Bs::name == Ds::name) && ...) && ((Ss::name == Ds::name) && ...), "urd::build_from: a builder's fields are its record's, in order");
    static_assert((!detail::holds_stored_key<member_type_t<Bs::member>>() && ...),
                  "urd::build_from: a builder holds a stored kind's key as a child (urd::child), not as a plain key");
    using T = kind_of_t<B>;
    (
        [&]
        {
            if constexpr (WritesLookupFields || !detail::is_lookup_field<data<T>, Ds>())
                detail::build_field<Ds::member, Ss::member>(target.*Bs::member, source, context, f);
        }(),
        ...);
}

/// A builder's fields from a record of U in any stored form (data<U>, its stored_ref: a record_ref or a reader of a
/// record laid out by its store).
template<typename U, typename C, typename D, typename Cx, typename F>
    requires(!Builder<D>)
void build_fields_of(builder<U, C>& target, const D& source, const Cx& context, F& f)
{ detail::build_fields<true>(typename builder<U, C>::fields {}, typename data<U>::fields {}, typename data<U>::fields {}, target, source, context, f); }

/// A builder's fields from another builder's of the same record (of any context: a builder read through its view, as
/// copying it into another repository does).
template<typename U, typename C, typename D, typename Cx, typename F>
void build_fields_of(builder<U, C>& target, const builder<U, D>& source, const Cx& context, F& f)
{ detail::build_fields<true>(typename builder<U, C>::fields {}, typename data<U>::fields {}, typename builder<U, D>::fields {}, target, source, context, f); }

/// Whether a builder B holds its own key in its member `index`: the last part of its record's key (a row's within its
/// relation, a numbered kind's whole key).
template<typename B>
concept HoldsOwnKey = HoldsIndexOf<B, key<kind_of_t<B>>>;

[[noreturn]] inline missing_key child_without_key()
{ throw std::invalid_argument("urd::pack: a child that is no key and holds no index that is its whole key (a row's) is interned first"); }
}  // namespace urd::detail
