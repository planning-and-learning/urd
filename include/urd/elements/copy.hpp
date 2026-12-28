// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once
// urd::copy: a record of one context written into another of its kinds (a repository layer into a sibling, say), as
// urd::clone copies a builder: where the target sees the record's context (to.sees(source): a key there names the same
// record), the record itself; otherwise each child copied first (through the fields, as build_from builds them), the
// values as they are, and the record interned into the target. It returns the record's view through the target. Included
// only by the sources that copy.
#include "urd/elements/children.hpp"
#include "urd/elements/index.hpp"
#include "urd/elements/pack.hpp"
#include "urd/elements/view.hpp"

#include <concepts>
#include <stdexcept>
#include <utility>

namespace urd
{
/// Whether a context tells whether it sees the records of another context of its type (`to.sees(source)`): whether a
/// key of `source` names the same record in `to` (`source` is `to`, or a layer `to` lies over). Contexts of different
/// types never see each other.
template<typename To>
concept Sees = requires(const To& to, const To& source) {
    { to.sees(source) } -> std::same_as<bool>;
};

/// Whether a context tells whether every record of kind T that `source` can name is one it sees
/// (`to.sees_all<T>(source)`): a key of T in `source` then names the same record in `to`, though `to` may not see
/// `source` (a sibling layer that holds no records of T of its own, say).
template<typename To, typename T>
concept SeesAll = requires(const To& to, const To& source) {
    { to.template sees_all<T>(source) } -> std::same_as<bool>;
};

/// Whether a context resolves keys K through another context of type C, one it nests (`to.resolving<K>()`: that
/// context, which resolves them itself): a key of such a record names it there, as it is.
template<typename To, typename K, typename C>
concept ResolvesThrough = requires(const To& to) {
    { to.template resolving<K>() } -> std::same_as<const C&>;
};

template<typename T>
struct copying;

/// The view through `to` of the record a stored view reads: under its own key where `to` sees its context, else of its
/// copy, its children copied first and its builder drawn from `storage` (checkout<T>()) and interned into `to` (insert(builder, storage)). The
/// caller answers for `to` fitting the record (a value that names a record further down, a row's objects say, is copied
/// as it is). A record whose key `to` resolves through a context it nests (ResolvesThrough) is not copied: its view through
/// that context where it sees the record's, else std::invalid_argument.
template<typename T, typename C, typename K, Sees To, typename Storage>
auto copy(const index_view<T, C, K>& view, To& to, Storage& storage);

/// The view through `to` of a copy of a record held outside a repository (a builder's, a record not interned yet): never
/// seen, so always copied.
template<RecordView V, Sees To, typename Storage>
auto copy(const V& view, To& to, Storage& storage);

/// How a record of kind T is copied into a context that does not see it: through its fields (in whatever form its store
/// keeps it: urd::stored_field), each child copied first (urd::copy; an element of a member whose elements are children
/// by their position too: urd::element_children), its values as they are, then interned under its key (urd::key_of).
template<typename T>
struct copying
{
    using key_type = key_t<T>;

    template<typename V, typename To, typename Storage>
    static key_type into(const V& view, To& to, Storage& storage)
    {
        auto built = storage.template checkout<T>();
        urd::build_from(view, *built, [&to, &storage](const auto& child) { return urd::copy(child, to, storage); });
        return to.insert(*built, storage).first.index();
    }
};

template<typename T, typename C, typename K, Sees To, typename Storage>
auto copy(const index_view<T, C, K>& view, To& to, Storage& storage)
{
    if constexpr (std::same_as<C, To>)
    {
        if (to.sees(view.context()))
            return urd::resolve(view.index(), std::as_const(to));
        return urd::resolve(copying<T>::into(view, to, storage), std::as_const(to));
    }
    else if constexpr (ResolvesThrough<To, K, C>)
    {
        const C& nested = to.template resolving<K>();
        if (nested.sees(view.context()))
            return urd::resolve(view.index(), nested);
        throw std::invalid_argument("urd::copy: a record of a context its target nests but does not see");
    }
    else
        return urd::resolve(copying<T>::into(view, to, storage), std::as_const(to));
}

template<RecordView V, Sees To, typename Storage>
auto copy(const V& view, To& to, Storage& storage)
{ return urd::resolve(copying<view_kind_t<V>>::into(view, to, storage), std::as_const(to)); }

}  // namespace urd
