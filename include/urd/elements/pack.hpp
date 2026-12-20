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
#include "urd/elements/pack_detail.hpp"
#include "urd/elements/view_decl.hpp"

#include <boost/mp11/algorithm.hpp>
#include <boost/mp11/list.hpp>
#include <concepts>
#include <cstddef>
#include <memory>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <variant>

namespace urd
{

/// A builder filled from the record a view reads, through the view's own context: each field in step with the record's
/// (urd::builder: the same names, in the same order), each child as the view f gives for the view of the element it
/// names (f(view of the child): a view in the builder's context, as copying into another repository gives it). The mirror of map_children(builder, scratch, f);
/// target's buffers are reused, its own index stays.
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

/// Every child of `children` that holds its key built from the record it names, read through `context`, into a builder
/// drawn from `source` (urd::builder_of: a pool or a storage), so that it no longer names a record of `context`.
template<typename T, typename C, typename K, typename Source>
    requires requires(basic_child<T, C, K>& held, Source& source) { urd::builder_of(held, source); }
void build_children(std::span<basic_child<T, C, K>> children, const C& context, Source& source)
{
    for (auto& held : children)
        if (const auto* key = std::get_if<K>(&held))
        {
            const auto stored = *key;
            urd::build_from(context.view(stored), urd::builder_of(held, source));
        }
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
builder<T, C>& build_found_from(const V& source, builder<T, C>& target)
{
    auto as_it_is = [](const auto& view) { return view; };
    detail::build_fields<false>(typename builder<T, C>::fields {},
                                typename data<T>::fields {},
                                typename data<T>::fields {},
                                target,
                                detail::view_access::stored(source),
                                source.context(),
                                as_it_is);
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

template<typename T, typename C>
shared_view<T, C, builder<T, C>> unpacked(const owning_view<T, C, builder<T, C>>& view)
{ return shared_view<T, C, builder<T, C>>::unowned(urd::record(view), &view.context()); }

template<typename T, typename C, typename K>
    requires Unpacks<C, T, K>
shared_view<T, C, builder<T, C>> unpacked(const index_view<T, C, K>& view)
{ return shared_view<T, C, builder<T, C>>(view.context().unpack(view.index()), &view.context()); }

/// Whether a view V unpacks (urd::unpacked takes it).
template<typename V>
concept Unpackable = requires(const V& view) { urd::unpacked(view); };

template<typename T, typename C, typename K>
    requires BuilderOnlyKind<T> || Unpacks<C, T, K>
shared_view<T, C, builder<T, C>> unpacked(const child_view<T, C, K>& view)
{
    return urd::visit_view(view, [](const auto& form) -> shared_view<T, C, builder<T, C>> { return urd::unpacked(form); });
}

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
template<RecordView V>
    requires std::same_as<record_of<V>, data<view_kind_t<V>>>
data<view_kind_t<V>> pack(const V& view)
{ return urd::clone(urd::record(view)); }

/// The record a child view reads: pack of the form it holds (its key's record, read through its context; or its
/// builder's).
template<InternedKind T, typename C, typename K>
    requires HandsOutRecordsBy<C, T, K>
data<T> pack(const child_view<T, C, K>& view)
{
    return urd::visit_view(view, [](const auto& form) -> data<T> { return urd::pack(form); });
}

/// Whether a view V packs (urd::pack takes it): defined after every overload of urd::pack, since the qualified call
/// finds only the overloads declared before it.
template<typename V>
concept Packable = requires(const V& view) { urd::pack(view); };

}  // namespace urd
