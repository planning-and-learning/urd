// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/assign.hpp"
#include "urd/elements/child.hpp"
#include "urd/elements/clone.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/flat.hpp"
#include "urd/elements/index.hpp"
#include "urd/elements/keyed.hpp"
#include "urd/elements/view.hpp"
#include "urd/elements/walk.hpp"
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

/// The children of a record of element type T, read through a context C: every key<U> of a kind C holds itself (its
/// view read through C: not a kind of a repository C nests; detail::child_of), found anywhere in the record's cista members: directly, in (nested) flat vectors, as a variant's alternative, in an
/// optional or a pair (std's or cista's, as urd::resolution reads them), or inside a member that names cista members
/// itself (urd::Serializable). U may be T: a key<T> nested in any of these shapes is a child (an (and (and ...))).
/// Only a direct member of type key<T> is not: that is the record's own handle. A direct key<T> member that links
/// to another record of type T (a parent) is therefore not a child either; nest it (an optional, say) to make it one.
/// They are handed out as the views their context makes, context.view(index) (urd::resolves), so callers never handle
/// raw indices. urd::map_variant_children instead hands out each variant slot whole (urd::resolve of it), so that a
/// callback may replace it by another alternative.
///
/// A builder's children are its urd::child members (a key, or a builder), found in std's containers: urd::map_children
/// of a builder writes its record with each child replaced by an index, and urd::insert interns a builder so (its built children first).
namespace urd
{

/// How the elements of a record's member Member are read where each is a child or a plain value by its position, as the
/// record and its context say (a row's values: by its relation's column types). Specialized beside the record, with
/// `child_type` (the key a child element holds), `is_child(stored, context, position)` (stored: the record in any of its
/// stored forms, urd::stored_field), `child(element)` (the key an element holds) and `element(child_type)` (an element
/// holding a key). urd's builders read such a member element by element (build_from: a child as the view it names).
template<auto Member>
struct element_children
{
};

/// Whether the elements of member Member are children or plain values by their position (element_children).
template<auto Member>
concept HasElementChildren = requires { typename element_children<Member>::child_type; };


/// The index an insert gives: of the pair (view or index, created) a repository's insert returns, of the interned
/// record's view (an index_view: its key), or the index itself.
template<typename U>
key<U> inserted_index(key<U> at) noexcept
{ return at; }

template<typename T, typename C, typename K>
K inserted_index(const index_view<T, C, K>& view) noexcept
{ return view.index(); }

/// An insert's result (std::set's convention): the interned record, as its view or its index (the overloads above),
/// and whether it was created.
template<typename A>
auto inserted_index(const std::pair<A, bool>& inserted) noexcept
{ return urd::inserted_index(inserted.first); }

/// What a key function gives for a child whose record it did not find (a lookup that interns nothing): its key is none.
struct missing_key
{
};

namespace detail
{
/// Whether a slot of type S is a child of a walk through context C: a key of a kind C holds itself, its view read
/// through C (child_context: not a kind of a repository C nests, nor of another).
template<typename S, typename C>
concept child_of = Key<std::remove_const_t<S>> && ViewsKeys<C, std::remove_const_t<S>>
                   && std::same_as<child_context_t<std::remove_const_t<S>, C>, C>;

/// walk over record's members, but for its own handle: a direct member of type key<T>.
template<typename T, typename R, typename F>
void walk_members(R& record, F f)
{
    for_each_cista_member(record,
                          [&]<typename M>(M& member)
                          {
                              if constexpr (!std::same_as<std::remove_const_t<M>, key<T>>)
                                  walk(member, f);
                          });
}

/// Assigns source's members to scratch's, all but scratch's own handle (a direct member of type key<T>, which stays as
/// it is: none in a checked-out scratch), each written in place (detail::assign_value: a flat vector keeps the memory
/// it has, so a scratch reused across calls allocates only where a member grows beyond what it held before).
template<typename T, typename R>
void assign_members(R& scratch, const R& source)
{
    [&]<auto... Ms>(Members<Ms...>)
    {
        (
            [&]
            {
                if constexpr (!std::same_as<std::remove_cvref_t<decltype(scratch.*Ms)>, key<T>>)
                    detail::assign_value(source.*Ms, scratch.*Ms);
            }(),
            ...);
    }(R::cista_members());
}

/// What an insert or a lookup gave, as the key K: the key itself, or the index an insert's result names
/// (urd::inserted_index); none for a key a lookup did not find (urd::missing_key, or an empty lookup result).
template<typename K, typename R>
K as_key(const R& inserted)
{
    using Result = std::remove_cvref_t<R>;
    if constexpr (std::same_as<Result, K>)
        return inserted;
    else if constexpr (std::same_as<Result, missing_key>)
        return K {};
    else if constexpr (StdOptional<Result>)  // a lookup's result: the optional of what it found
        return inserted.has_value() ? detail::as_key<K>(*inserted) : K {};
    else
        return urd::inserted_index(inserted);
}

/// What a child's form holds, as a key function takes it: its key (interned), its builder (built: read), or its record
/// not interned yet (held: writable, interning may prepare it).
template<Key K>
const K& form_of(const K& interned) noexcept
{ return interned; }  // NOLINT(bugprone-return-const-ref-from-parameter): called with a child's form held, never a temporary

template<typename U, typename C>
const builder<U, C>& form_of(const handle<builder<U, C>>& built) noexcept
{ return *built; }

/// A built child of a source written into (insert and find write a child's key and its other fields back into it).
template<typename U, typename C>
builder<U, C>& form_of(handle<builder<U, C>>& built) noexcept
{ return *built; }



}  // namespace detail

/// A builder B of a record of U, read (const) or written into (its children given back their keys): the source of
/// map_children. One template over the source's constness: a child's form is handed to f as the source holds it.
template<typename B, typename U>
concept BuilderOf = Builder<std::remove_const_t<B>> && std::same_as<kind_of_t<std::remove_const_t<B>>, U>;

namespace detail
{

template<typename U, typename B, typename F>
void assign_built(data<U>& target, B& source, F& f);

/// A variant member: the alternative it holds, at the same position.
template<typename... Ms, typename B, typename F>
void assign_alternative(flat_variant<Ms...>& target, B& source, F& f);

/// A builder's member written into its record's member of the same position, converted: a child (urd::child) as the key
/// f gives for what it holds, std's containers (and a Store of children, in its order) as the flat ones, a value as it is.
/// The source B is read (const) or written into: what its children hold goes to f as the source holds it (a builder
/// writable where the source is), so that an insert or a lookup gives each built child its key back.
template<typename M, typename B, typename F>
void assign_member(M& target, B& source, F& f)
{
    using Source = std::remove_const_t<B>;
    if constexpr (std::same_as<M, Source>)
        detail::assign_value(std::as_const(source), target);
    else if constexpr (Child<Source>)
        std::visit([&](auto& form) { target = detail::as_key<M>(f(detail::form_of(form))); }, source);
    else if constexpr (FlatVector<M> && (StdVector<Source> || is_store<Source>) )
    {
        using size_type = typename M::size_type;
        target.resize(static_cast<size_type>(source.size()));
        auto at = size_type { 0 };
        for (auto& element : source)
            detail::assign_member(target[at++], element, f);
    }
    else if constexpr (FlatOptional<M> && StdOptional<Source>)
    {
        if (!source.has_value())
            target.reset();
        else
        {
            auto value = std::remove_cvref_t<decltype(*target)>();
            detail::assign_member(value, *source, f);
            target = std::move(value);
        }
    }
    else if constexpr (FlatPair<M> && pair_value<Source>)
    {
        detail::assign_member(target.first, source.first, f);
        detail::assign_member(target.second, source.second, f);
    }
    else if constexpr (FlatVariant<M> && StdVariant<Source>)
        detail::assign_alternative(target, source, f);
    else
        static_assert(false, "urd::map_children: a builder's member is written into its record's member");
}

/// The alternative at I of a variant member, which the source holds.
template<std::size_t I, typename... Ms, typename B, typename F>
void assign_alternative_at(flat_variant<Ms...>& target, B& source, F& f)
{
    auto value = std::variant_alternative_t<I, std::variant<Ms...>>();
    detail::assign_member(value, std::get<I>(source), f);
    target = std::move(value);
}

template<typename... Ms, typename B, typename F>
void assign_alternative(flat_variant<Ms...>& target, B& source, F& f)
{
    constexpr auto alternatives = std::variant_size_v<std::remove_const_t<B>>;
    static_assert(sizeof...(Ms) == alternatives, "urd::map_children: a builder's variant member has its record's alternatives");
    // One fold over the alternatives (not a recursion through them): the instantiation depth does not grow with their
    // number.
    [&]<std::size_t... I>(std::index_sequence<I...> /*alternatives*/)
    {
        static_cast<void>(((source.index() == I && (detail::assign_alternative_at<I>(target, source, f), true)) || ...));
    }(std::make_index_sequence<alternatives> {});
}

/// A builder's fields written into its record's, in step (the same names, in the same order).
template<typename... Ds, typename... Bs, typename D, typename B, typename F>
void assign_fields(Fields<Ds...> /*record*/, Fields<Bs...> /*built*/, D& target, B& source, F& f)
{
    static_assert(sizeof...(Ds) == sizeof...(Bs), "urd::map_children: a builder has its record's fields");
    static_assert(((Ds::name == Bs::name) && ...), "urd::map_children: a builder's fields are its record's, in order");
    (detail::assign_member(target.*Ds::member, source.*Bs::member, f), ...);
}

template<typename U, typename B, typename F>
void assign_built(data<U>& target, B& source, F& f)
{ detail::assign_fields(data<U>::fields(), std::remove_const_t<B>::fields(), target, source, f); }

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

/// Whether member M is one a lookup of a record D writes: one that identifies it (identifying_members_of) or one the
/// known parts of its key are read from (key_members_of).
template<typename D, auto M>
consteval bool is_lookup_member() noexcept
{ return detail::is_member_of<M>(urd::identifying_members_of<D>()) || detail::is_member_of<M>(urd::key_members_of<D>()); }

/// Whether one of the members Ms is of type K.
template<typename K, auto... Ms>
consteval bool has_member_of_type(Members<Ms...> /*members*/) noexcept
{ return (std::same_as<std::remove_cv_t<member_type_t<Ms>>, K> || ...); }

/// Whether the known parts Ps of a key (all but its last, which the store writes: none for a key of one part) are each
/// held by a member a lookup of D writes: one of type key<P> among its identifying or key members.
template<typename D, typename... Ps>
consteval bool holds_known_parts(boost::mp11::mp_list<Ps...> /*known*/) noexcept
{ return ((detail::has_member_of_type<key<Ps>>(urd::identifying_members_of<D>()) || detail::has_member_of_type<key<Ps>>(urd::key_members_of<D>())) && ...); }

/// The known parts of T's key: all but the last.
template<typename T>
using known_parts_of = boost::mp11::mp_pop_back<boost::mp11::mp_rename<key_t<T>, boost::mp11::mp_list>>;

/// A builder's fields that a lookup writes (is_lookup_member) written into its record's, in step (assign_fields); the
/// others emptied (empty_member: their buffers kept), so that the scratch record holds nothing of an earlier one.
template<typename... Ds, typename... Bs, typename D, typename B, typename F>
void assign_lookup_fields(Fields<Ds...> /*record*/, Fields<Bs...> /*built*/, D& target, B& source, F& f)
{
    static_assert(sizeof...(Ds) == sizeof...(Bs), "urd::map_lookup_children: a builder has its record's fields");
    static_assert(((Ds::name == Bs::name) && ...), "urd::map_lookup_children: a builder's fields are its record's, in order");
    (
        [&]
        {
            if constexpr (detail::is_lookup_member<D, Ds::member>())
                detail::assign_member(target.*Ds::member, source.*Bs::member, f);
            else
                detail::empty_member(target.*Ds::member);
        }(),
        ...);
}
}  // namespace detail

/// Whether a record of T is looked up by some of its fields: those that identify it and those the known parts of its
/// key are read from (key_members_of), each a field's member; together they hold every known part of its key (a member
/// of type key<P> for each part P but the last). What a lookup writes of a builder (map_lookup_children) and leaves to
/// read back into it (build_non_lookup_from). The key's known parts are checked by their types: which member key()
/// reads is its body's, so a key read from a member of another kind, or a part read from a member that is not declared
/// while another of its type is, is not caught.
template<typename T>
concept LookedUpByFields =
    HasFields<data<T>> && Identifiable<data<T>> && detail::members_are_fields(urd::identifying_members_of<data<T>>(), data<T>::fields())
    && detail::members_are_fields(urd::key_members_of<data<T>>(), data<T>::fields()) && detail::holds_known_parts<data<T>>(detail::known_parts_of<T> {});

namespace detail
{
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
}  // namespace detail

/// Calls f(context.view(child)) for every child of a record of T (in any stored form: data<T>, its stored_ref), field by
/// field in order: its children (detail::child_of), and the elements of a member that are children by their position.
template<typename T, typename R, typename C, typename F>
void for_each_child(const R& record, const C& context, F f)
{
    if constexpr (RecordFields<T>)
        [&]<typename... Ds>(Fields<Ds...> /*record*/) { (detail::visit_field_children<Ds::member>(record, context, f), ...); }(data<T>::fields());
    else
        detail::walk_members<T>(record,
                                [&]<typename S>(S& child)
                                    requires detail::child_of<S, C> { f(context.view(child)); });  // a plain value of its own: its members
}

/// for_each_child of the record a view reads, in its stored form, through its own context: the way to visit a view's
/// children without handing its stored form out of urd (detail::view_access).
template<typename T, ViewOf<T> V, typename F>
void for_each_child(const V& source, F f)
{ urd::for_each_child<T>(detail::view_access::stored(source), source.context(), std::move(f)); }

/// source (a record of T in any stored form) with every child c replaced by what f(context.view(c)) reads, stored as c
/// (detail::store), field by field, written into scratch, which it returns: f returns an index of c's type, or a view of
/// one; an element of a member that is a child by its position likewise. source is read, not copied (a record is
/// move-only): scratch's fields are assigned from it (detail::assign_fields_from), so a scratch reused across calls (a
/// checked-out builder) allocates nothing once its members have grown; scratch's own handle stays as it is.
template<typename T, typename S, typename R, typename C, typename F>
R& map_children(const S& source, R& scratch, const C& context, F f)
{
    if constexpr (RecordFields<T>)
    {
        detail::assign_fields_from<T>(scratch, source);
        [&]<typename... Ds>(Fields<Ds...> /*record*/) { (detail::map_field_children<Ds::member>(scratch, source, context, f), ...); }(data<T>::fields());
    }
    else
    {
        // a plain value of its own (no record): its members, as they are held
        detail::assign_members<T>(scratch, source);
        detail::walk_members<T>(scratch,
                                [&]<typename X>(X& child)
                                    requires detail::child_of<X, C> { detail::store(child, f(context.view(child))); });
    }
    return scratch;
}

/// The record of a builder, written into scratch (a reused record: its buffers kept, its own handle as it is): each
/// field in step with the builder's (urd::builder: the same names, in the same order), each child (urd::child: interned,
/// built, or a record not interned yet; a vector's elements one by one, each in its own form) replaced by the key f
/// gives for what it holds: f(key) for a key, f(builder&) for a builder; f returns a key, a view of one, the pair a
/// repository's insert returns, or missing_key. std's containers are written as the flat ones.
template<typename T, BuilderOf<T> B, typename F>
data<T>& map_children(B& source, data<T>& scratch, F f)
{
    detail::assign_built(scratch, source, f);
    return scratch;
}

/// map_children of the fields a lookup writes (LookedUpByFields: those that identify the record and those the known
/// parts of its key are read from), each child replaced by the key f gives for it, the other fields of scratch emptied:
/// what a lookup by identity writes (a child of a field that does not identify the record is not looked up).
template<LookedUpByFields T, BuilderOf<T> B, typename F>
data<T>& map_lookup_children(B& source, data<T>& scratch, F f)
{
    detail::assign_lookup_fields(data<T>::fields(), std::remove_const_t<B>::fields(), scratch, source, f);
    return scratch;
}

/// The parts Ps of its key a record is known by before it is stored (its key(), all but the last part, which its store
/// writes): what it is inserted under. None for a key of one part.
template<typename... Ps, typename T>
key<Ps...> built_key(const data<T>& record)
{
    if constexpr (sizeof...(Ps) == 0)
        return key<>();
    else
    {
        const auto whole = record.key();
        return key<Ps...>(whole.template get<Ps>()...);
    }
}

/// Interns a builder: its record written into scratch (map_children), each child as the key `insert` gives it, then the
/// record inserted. `insert` takes every form a child holds: an interned child's key (kept as it is), a built one's builder (interned again, with a scratch
/// record of its own) and a record not interned yet, of every kind the builder holds, and inserts it into the repository that holds its kind; so built children
/// first. A child of a kind another context holds must be interned there: insert takes only its key (a built one or a record of that kind does not compile).
/// Returns what insert(scratch) returns.
template<typename T, BuilderOf<T> B, typename Insert>
decltype(auto) insert(B& built, data<T>& scratch, Insert insert)
{
    urd::map_children(built, scratch, [&](auto& form) -> decltype(auto) { return insert(form); });
    return insert(scratch);
}

namespace detail
{
[[noreturn]] inline missing_key child_not_interned() { throw std::invalid_argument("urd::child_record: a built child's own children are interned first"); }
}  // namespace detail

/// The record of a built child, as another repository interns it (writable: an insert prepares it in place): its
/// builder's written into scratch (map_children), its own children interned already, kept as their keys (one that is not
/// throws std::invalid_argument). An interned child has its key instead (std::bad_variant_access).
template<typename T, typename C, typename K>
data<T>& child_record(basic_child<T, C, K>& held, data<T>& scratch)
{
    return urd::map_children(urd::built(held),
                             scratch,
                             []<typename Form>(Form& form)
                             {
                                 using Plain = std::remove_const_t<Form>;
                                 if constexpr (Builder<Plain>)
                                     return detail::child_not_interned();
                                 else
                                     return Plain(form);
                             });
}

/// map_children of the record a view reads, through its own context: the way to rebuild a record from a view without
/// handing its stored form out of urd (detail::view_access).
template<typename T, ViewOf<T> V, typename R, typename F>
R& map_children(const V& source, R& scratch, F f)
{ return urd::map_children<T>(detail::view_access::stored(source), scratch, source.context(), std::move(f)); }

/// map_children, but every flat_variant slot (one not inside another variant; any alternatives, children or not) is
/// replaced whole, in scratch: by f(urd::resolve(slot, context)) stored as the slot (detail::store), f called with the std::variant of the slot's
/// alternatives resolved (an empty slot throws std::bad_variant_access). f returns that variant, another of its
/// alternatives (a view or index of another alternative type), or anything else the slot's type stores or
/// one of its alternatives. The walk does not descend into a slot: the children (and nested variants) inside it are
/// f's to map. Children outside variants are replaced as map_children replaces them, so f is an overload set (or a
/// generic callback) taking both the views and the resolved variants.
template<typename T, typename R, typename C, typename F>
R& map_variant_children(const R& source, R& scratch, const C& context, F f)
{
    detail::assign_members<T>(scratch, source);
    detail::walk_members<T>(scratch,
                            [&]<typename S>(S& slot)
                                requires(detail::child_of<S, C> || FlatVariant<S>) { detail::store(slot, f(urd::resolve(std::as_const(slot), context))); });
    return scratch;
}

/// map_variant_children of the record a view reads, through its own context (detail::view_access).
template<typename T, ViewOf<T> V, typename R, typename F>
R& map_variant_children(const V& source, R& scratch, F f)
{ return urd::map_variant_children<T>(detail::view_access::record(source), scratch, source.context(), std::move(f)); }

}  // namespace urd

