// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// A record and its builder, each made from the other: pack, a builder's record (or the record a view reads);
// unpacked, an interned record as a builder its context hands out; build_from, a builder filled from the record a view
// reads, each child the view it names.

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

namespace urd
{

namespace detail
{
/// Whether a builder's field of type B holds a key of a stored kind as it is, at any depth (std's containers): a
/// builder holds such a key as a child (urd::child), which takes the key or a builder, never as a plain key.
template<typename B>
consteval bool holds_stored_key()
{
    if constexpr (Key<B>)
        return stored_record<typename B::element_type>;
    else if constexpr (Child<B>)
        return false;
    else if constexpr (StdVector<B> || StdOptional<B>)
        return detail::holds_stored_key<typename B::value_type>();
    else if constexpr (pair_value<B>)
        return detail::holds_stored_key<typename B::first_type>() || detail::holds_stored_key<typename B::second_type>();
    else if constexpr (StdVariant<B>)
        return []<typename... As>(boost::mp11::mp_list<As...> /*alternatives*/)
        { return (detail::holds_stored_key<As>() || ...); }(boost::mp11::mp_rename<B, boost::mp11::mp_list> {});
    else
        return false;
}
}  // namespace detail

namespace detail
{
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
        detail::assign_mapped(target, member, map);
    }
}

template<typename... Bs, typename... Ds, typename... Ss, typename B, typename D, typename Cx, typename F>
void build_fields(Fields<Bs...> /*built*/, Fields<Ds...> /*record*/, Fields<Ss...> /*source*/, B& target, const D& source, const Cx& context, F& f)
{
    static_assert(sizeof...(Bs) == sizeof...(Ds) && sizeof...(Ss) == sizeof...(Ds), "urd::build_from: a builder has its record's fields");
    static_assert(((Bs::name == Ds::name) && ...) && ((Ss::name == Ds::name) && ...), "urd::build_from: a builder's fields are its record's, in order");
    static_assert((!detail::holds_stored_key<member_type_t<Bs::member>>() && ...),
                  "urd::build_from: a builder holds a stored kind's key as a child (urd::child), not as a plain key");
    (detail::build_field<Ds::member, Ss::member>(target.*Bs::member, source, context, f), ...);
}

/// A builder's fields from a record of U in any stored form (data<U>, its stored_ref: a record_ref or a reader of a
/// record laid out by its store).
template<typename U, typename C, typename D, typename Cx, typename F>
    requires(!Builder<D>)
void build_fields_of(builder<U, C>& target, const D& source, const Cx& context, F& f)
{ detail::build_fields(builder<U, C>::fields(), data<U>::fields(), data<U>::fields(), target, source, context, f); }

/// A builder's fields from another builder's of the same record (of any context: a builder read through its view, as
/// copying it into another repository does).
template<typename U, typename C, typename D, typename Cx, typename F>
void build_fields_of(builder<U, C>& target, const builder<U, D>& source, const Cx& context, F& f)
{ detail::build_fields(builder<U, C>::fields(), data<U>::fields(), builder<U, D>::fields(), target, source, context, f); }

/// A builder's fields that a lookup does not write (is_lookup_member) built from the record's (build_fields), the others
/// left as they are.
template<typename... Bs, typename... Ds, typename B, typename D, typename Cx, typename F>
void build_non_lookup_fields(Fields<Bs...> /*built*/, Fields<Ds...> /*record*/, B& target, const D& source, const Cx& context, F& f)
{
    static_assert(sizeof...(Bs) == sizeof...(Ds), "urd::build_non_lookup_from: a builder has its record's fields");
    static_assert(((Bs::name == Ds::name) && ...), "urd::build_non_lookup_from: a builder's fields are its record's, in order");
    using T = kind_of_t<B>;
    (
        [&]
        {
            if constexpr (!detail::is_lookup_member<data<T>, Ds::member>())
                detail::build_field<Ds::member, Ds::member>(target.*Bs::member, source, context, f);
        }(),
        ...);
}

/// Whether a builder B holds its own key in its member `index`: the last part of its record's key (a row's within its
/// relation, a numbered kind's whole key).
template<typename B>
concept HoldsOwnKey = HoldsIndex<B> && std::same_as<std::remove_cvref_t<decltype(std::declval<const B&>().index)>, key<kind_of_t<B>>>;
}  // namespace detail

/// A builder filled from the record a view reads, through the view's own context: each field in step with the record's
/// (urd::builder: the same names, in the same order), each child as the view f gives for the view of the element it
/// names (f(view of the child): a view in the builder's context, as copying into another repository gives it). The mirror of map_children(builder, scratch, f); target's buffers are reused, its own index stays.
template<typename T, typename C, ViewOf<T> V, typename F>
builder<T, C>& build_from(const V& source, builder<T, C>& target, F f)
{
    detail::build_fields_of(target, detail::view_access::stored(source), source.context(), f);
    return target;
}

/// build_from with each child as the view it names: a builder filled from a record of its own repository, or from
/// another builder of it (its buffers reused, its own index kept).
template<typename T, typename C, ViewOf<T> V>
builder<T, C>& build_from(const V& source, builder<T, C>& target)
{
    return urd::build_from(source, target, [](const auto& view) { return view; });
}

/// A builder given the key of the record an interned view reads (the record it was stored as), where it holds its own
/// (detail::HoldsOwnKey: the last part of the view's key); else left as it is.
template<Indexed V, typename T, typename C>
builder<T, C>& build_key_from(const V& source, builder<T, C>& target)
{
    if constexpr (detail::HoldsOwnKey<builder<T, C>>)
        target.index = source.index().template get<T>();
    return target;
}

/// A builder made the stored record that an interned view reads, which it is identified with (a lookup by identity
/// found it, or an insert found it stored already): its fields a lookup does not write (LookedUpByFields: those that
/// neither identify the record nor hold its key's known parts) built from the record's through the view's context (as
/// build_from builds them), the fields a lookup writes left as they are (they equal the record's), and its own key the view's (build_key_from).
template<Indexed V, LookedUpByFields T, typename C>
builder<T, C>& build_non_lookup_from(const V& source, builder<T, C>& target)
{
    const auto as_it_is = [](const auto& view) { return view; };
    detail::build_non_lookup_fields(builder<T, C>::fields(), data<T>::fields(), target, detail::view_access::stored(source), source.context(), as_it_is);
    return urd::build_key_from(source, target);
}

/// Whether a context C unpacks a key K of a T: hands out a builder of the record it names, shared, owned as the context
/// decides (a builder from its pool, given back with the last copy).
template<typename C, typename T, typename K = key_t<T>>
concept Unpacks = requires(const C& context, const K& key) {
    { context.unpack(key) } -> std::same_as<std::shared_ptr<const builder<T, C>>>;
};

/// A reading of a T as a builder's view, shared: a builder's view the builder itself, unowned (a shared view itself);
/// an index view the builder its context unpacks its key into (Unpacks), released with the last copy; a child view that
/// of what it holds,
/// where each of its forms unpacks (Unpackable).
template<typename T, typename C>
shared_view<T, C, builder<T, C>> unpacked(const shared_view<T, C, builder<T, C>>& view)
{ return view; }

template<typename T, typename C>
shared_view<T, C, builder<T, C>> unpacked(const borrowed_view<T, C, builder<T, C>>& view)
{ return shared_view<T, C, builder<T, C>>::unowned(urd::record(view), &view.context()); }

template<typename T, typename C, typename K>
    requires Unpacks<C, T, K>
shared_view<T, C, builder<T, C>> unpacked(const index_view<T, C, K>& view)
{ return shared_view<T, C, builder<T, C>>(view.context().unpack(view.index()), &view.context()); }

/// Whether a view V unpacks (urd::unpacked takes it).
template<typename V>
concept Unpackable = requires(const V& view) { urd::unpacked(view); };

namespace detail
{
/// Whether each view of the variant Forms unpacks (Unpackable).
template<typename Forms>
inline constexpr bool unpackable_forms = false;
template<typename... Vs>
inline constexpr bool unpackable_forms<std::variant<Vs...>> = (Unpackable<Vs> && ...);
}  // namespace detail

template<typename T, typename C, typename K>
    requires detail::unpackable_forms<typename child_view<T, C, K>::form_type>
shared_view<T, C, builder<T, C>> unpacked(const child_view<T, C, K>& view)
{
    return urd::visit_view(view, [](const auto& form) -> shared_view<T, C, builder<T, C>> { return urd::unpacked(form); });
}

namespace detail
{
[[noreturn]] inline missing_key child_without_key()
{ throw std::invalid_argument("urd::pack: a child that is no key and holds no index that is its whole key (a row's) is interned first"); }
}  // namespace detail

/// The record of a builder, as it stands: each field in step with the builder's, each child as the key it has (an
/// interned child's key; a built child's builder's own index, which is none where that builder is not interned); its own
/// index the builder's. A built child
/// whose index is not its whole key (a row's) has none to give: std::invalid_argument (it is interned first).
template<typename T, typename C>
data<T> pack(const builder<T, C>& built)
{
    auto record = data<T>();
    urd::map_children(built,
                      record,
                      []<typename Form>(Form& form)
                      {
                          using Plain = std::remove_const_t<Form>;
                          if constexpr (Key<Plain>)
                              return Plain(form);
                          else if constexpr (detail::HoldsWholeKey<Plain>)
                              return form.index;
                          else
                              return detail::child_without_key();
                      });
    if constexpr (HoldsIndex<data<T>> && HoldsIndex<builder<T, C>>)
        record.index = built.index;
    return record;
}

/// pack of the builder a view reads.
template<BuilderView V>
data<view_kind_t<V>> pack(const V& view)
{ return urd::pack(urd::record(view)); }

/// The record an interned view reads, read out of its stored form field by field (urd::stored_field: in place for a
/// record held whole, by value from a record laid out by its store); its own index the view's key, where that is its
/// whole key (not a row's).
template<typename T, typename C, typename K>
    requires HandsOutRecordsBy<C, T, K>
data<T> pack(const index_view<T, C, K>& view)
{
    auto record = data<T>();
    detail::assign_fields_from<T>(record, detail::view_access::stored(view));
    if constexpr (detail::HoldsWholeKey<data<T>> && std::same_as<K, key_t<T>>)
        record.index = view.index();
    return record;
}

/// The record a view of a record outside a store holds, copied (urd::clone).
template<typename T, typename C>
data<T> pack(const borrowed_view<T, C, data<T>>& view)
{ return urd::clone(urd::record(view)); }

namespace detail
{
/// Whether a form V of a child view packs: urd::pack as declared up to here (a builder's, a view's), which a child
/// view's own overload below requires of its forms.
template<typename V>
concept PackableForm = requires(const V& view) { urd::pack(view); };

/// Whether each view of the variant Forms packs (PackableForm).
template<typename Forms>
inline constexpr bool packable_forms = false;
template<typename... Vs>
inline constexpr bool packable_forms<std::variant<Vs...>> = (PackableForm<Vs> && ...);
}  // namespace detail

/// The record a child view reads: pack of the form it holds, where each of its forms packs (detail::PackableForm).
template<typename T, typename C, typename K>
    requires detail::packable_forms<typename child_view<T, C, K>::form_type>
data<T> pack(const child_view<T, C, K>& view)
{
    return urd::visit_view(view, [](const auto& form) -> data<T> { return urd::pack(form); });
}

/// Whether a view V packs (urd::pack takes it): defined after every overload of urd::pack, since the qualified call
/// finds only the overloads declared before it.
template<typename V>
concept Packable = requires(const V& view) { urd::pack(view); };

}  // namespace urd
