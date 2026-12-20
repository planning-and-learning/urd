// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/assign.hpp"
#include "urd/elements/child.hpp"
#include "urd/elements/children_detail.hpp"
#include "urd/elements/clone.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/flat_containers.hpp"
#include "urd/elements/index.hpp"
#include "urd/elements/keyed.hpp"
#include "urd/elements/view.hpp"
#include "urd/elements/view_detail.hpp"
#include "urd/traits.hpp"

#include <boost/mp11/algorithm.hpp>
#include <boost/mp11/bind.hpp>
#include <concepts>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

/// The children of a record of element type T, read through a context C: every key<U> of a kind C holds itself (its
/// view read through C: not a kind of a repository C nests; detail::child_of), found anywhere in the record's cista members: directly, in (nested) flat
/// vectors, as a variant's alternative, in an optional or a pair (std's or cista's, as urd::resolution reads them), or inside a member that names cista members
/// itself (urd::Serializable). U may be T: a key<T> nested in any of these shapes is a child (an (and (and ...))).
/// Only a direct member of type key<T> is not: that is the record's own handle. A direct key<T> member that links
/// to another record of type T (a parent) is therefore not a child either; nest it (an optional, say) to make it one.
/// They are handed out as the views their context makes, context.view(index) (urd::resolves), so callers never handle
/// raw indices. urd::map_variant_children instead hands out each variant slot whole (urd::resolve of it), so that a
/// callback may replace it by another alternative.
///
/// A builder's children are its urd::child members (a key, or a builder), found in its containers (sequence Stores, std's optionals and variants):
/// urd::map_children of a builder writes its record with each child replaced by an index, and urd::insert interns a builder so (its built children first).
namespace urd
{

/// A builder B of a record of U, read (const) or written into (its children given back their keys): the source of
/// map_children. One template over the source's constness: a child's form is handed to f as the source holds it.
template<typename B, typename U>
concept BuilderOf = Builder<std::remove_const_t<B>> && std::same_as<kind_of_t<std::remove_const_t<B>>, U>;

/// Whether a record of T is looked up by some of its fields: those that identify it, each a field's member, and those
/// a known part of its key is read from (urd::key_part); together they hold every known part of its key (a field of
/// type key<P> for each part P but the last). What a lookup writes of a builder (map_lookup_children) and leaves to read
/// back into it (build_found_from).
template<typename T>
concept LookedUpByFields =
    HasFields<data<T>> && Identifiable<data<T>> && detail::members_are_fields(urd::identifying_members_t<data<T>> {}, typename data<T>::fields {})
    && detail::writes_known_parts<data<T>>(detail::known_parts_of<T> {});

/// Calls f(context.view(child)) for every child of a record of T (in any stored form: data<T>, its stored_ref), field by
/// field in order: its children (detail::child_of), and the elements of a member that are children by their position.
template<RecordFields T, typename R, typename C, typename F>
void for_each_child(const R& record, const C& context, F f)
{
    [&]<typename... Ds>(Fields<Ds...> /*record*/) { (detail::visit_field_children<Ds::member>(record, context, f), ...); }(typename data<T>::fields {});
}

/// for_each_child of the record a view reads, in its stored form, through its own context: the way to visit a view's
/// children without handing its stored form out of urd (detail::view_access).
template<RecordFields T, ViewOf<T> V, typename F>
void for_each_child(const V& source, F f)
{ urd::for_each_child<T>(detail::view_access::stored(source), source.context(), std::move(f)); }

/// source (a record of T in any stored form) with every child c replaced by what f(context.view(c)) reads, stored as c
/// (detail::store), field by field, written into scratch, which it returns: f returns an index of c's type, or a view of
/// one; an element of a member that is a child by its position likewise. source is read, not copied (a record is
/// move-only): scratch's fields are assigned from it (detail::assign_fields_from), so a scratch reused across calls (a
/// checked-out builder) allocates nothing once its members have grown; scratch's own handle stays as it is.
template<RecordFields T, typename S, typename R, typename C, typename F>
R& map_children(const S& source, R& scratch, const C& context, F f)
{
    detail::assign_fields_from<T>(scratch, source);
    [&]<typename... Ds>(Fields<Ds...> /*record*/) { (detail::map_field_children<Ds::member>(scratch, source, context, f), ...); }(typename data<T>::fields {});
    return scratch;
}

/// The record of a builder, written into scratch (a reused record: its buffers kept, its own handle as it is): each
/// field in step with the builder's (urd::builder: the same names, in the same order), each child (urd::child: interned
/// or built; a vector's elements one by one, each in its own form) replaced by the key f
/// gives for what it holds: f(key) for a key, f(builder&) for a builder; f returns a key, a view of one, the pair a
/// repository's insert returns, or missing_key. Its sequence Stores are written as flat vectors.
template<typename T, BuilderOf<T> B, typename F>
data<T>& map_children(B& source, data<T>& scratch, F f)
{
    write(scratch, source, f, detail::writes {});
    return scratch;
}

/// map_children of the fields a lookup writes (LookedUpByFields: those that identify the record and those the known
/// parts of its key are read from), each child replaced by the key f gives for it, the other fields of scratch emptied:
/// what a lookup by identity writes (a child of a field that does not identify the record is not looked up).
template<LookedUpByFields T, BuilderOf<T> B, typename F>
data<T>& map_lookup_children(B& source, data<T>& scratch, F f)
{
    detail::assign_lookup_fields(typename data<T>::fields {}, typename std::remove_const_t<B>::fields {}, scratch, source, f);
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
/// record inserted. `insert` takes every form a child holds, of every kind the builder holds: an interned child's key
/// (kept as it is) and a built one's builder (interned again, with a scratch record of its own), which it inserts into
/// the repository that holds its kind; so built children first. A child of a kind another context holds must be
/// interned there: insert takes only its key (a built one of that kind does not compile).
/// Returns what insert(scratch) returns.
template<typename T, BuilderOf<T> B, typename Insert>
decltype(auto) insert(B& built, data<T>& scratch, Insert insert)
{
    urd::map_children(built, scratch, [&](auto& form) -> decltype(auto) { return insert(form); });
    return insert(scratch);
}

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
template<RecordFields T, ViewOf<T> V, typename R, typename F>
R& map_children(const V& source, R& scratch, F f)
{ return urd::map_children<T>(detail::view_access::stored(source), scratch, source.context(), std::move(f)); }

/// map_children, but every flat_variant slot (one not inside another variant; any alternatives, children or not) is
/// replaced whole, in scratch: by f(urd::resolve(slot, context)) stored as the slot (detail::store), f called with the std::variant of the slot's
/// alternatives resolved (an empty slot throws std::bad_variant_access). f returns that variant, another of its
/// alternatives (a view or index of another alternative type), or anything else the slot's type stores or
/// one of its alternatives. The walk does not descend into a slot: the children (and nested variants) inside it are
/// f's to map. Children outside variants are replaced as map_children replaces them, so f is an overload set (or a
/// generic callback) taking both the views and the resolved variants.
template<RecordFields T, typename R, typename C, typename F>
R& map_variant_children(const R& source, R& scratch, const C& context, F f)
{
    detail::assign_fields_from<T>(scratch, source);
    auto replace = [&]<typename S>(S& slot)
        requires(detail::child_of<S, C> || FlatVariant<S>) { detail::store(slot, f(urd::resolve(std::as_const(slot), context))); };
    [&]<typename... Ds>(Fields<Ds...> /*record*/) { (detail::walk(scratch.*Ds::member, replace), ...); }(typename data<T>::fields {});
    return scratch;
}

/// map_variant_children of the record a view reads, through its own context (detail::view_access).
template<RecordFields T, ViewOf<T> V, typename R, typename F>
R& map_variant_children(const V& source, R& scratch, F f)
{ return urd::map_variant_children<T>(detail::view_access::record(source), scratch, source.context(), std::move(f)); }

}  // namespace urd
