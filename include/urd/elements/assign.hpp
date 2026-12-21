// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// Writing one form of a record into another, field by field and in place, keeping what the target holds (its elements,
// their buffers and handles): a builder from its record or from what its fields take (urd::assign, urd::append,
// urd::fill), and a record from its builder (urd::map_children). One overload set, detail::write, both ways.

#pragma once

#include "urd/elements/assign_detail.hpp"
#include "urd/elements/child.hpp"
#include "urd/elements/clone.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/flat_containers.hpp"
#include "urd/elements/handle.hpp"
#include "urd/elements/index.hpp"
#include "urd/elements/view_detail.hpp"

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

/// Whether urd::assign writes an S into a B (detail::write, each key as it is).
template<typename B, typename S>
concept Assigns = detail::Writes<B, const S, detail::key_as_it_is>;

/// Writes `source` into `into` in place, as a builder's field takes it, keeping what `into` holds where it can (its
/// elements, their buffers and handles: nothing is allocated once it has grown):
/// - a value of its own type: copied in place (a child into its own, urd::clone_into; a value with fields field by
///   field, a move-only record too);
/// - a child: its key; the view of an interned record or an insert's result (its key); a handle;
/// - a builder from its record: field by field, each from the record's of the same position;
/// - a sequence Store from a range of what an element takes, element by element in place, its surplus erased;
/// - a std::optional from an optional of what its element takes (none: none), or from what its element takes;
/// - a pair from a pair, part by part;
/// - a std::variant from a variant of as many alternatives, at the same position; from another variant, the alternative
///   it holds as one source; from anything else, into the first alternative that takes it;
/// - anything else as its operator= takes it.
template<typename B, typename S>
    requires Assigns<B, S>
void assign(B& into, const S& source)
{
    auto map = detail::key_as_it_is {};
    write(into, source, map, detail::writes {});
}

/// Appends to a builder's list an element written from `source`, as urd::assign writes it into a new element (a view, a
/// key, a builder, a value of its own type).
template<SequenceStore List, typename S>
    requires Assigns<std::ranges::range_value_t<List>, S>
void append(List& into, const S& source)
{ urd::assign(into.emplace_back(), source); }

/// Appends to a builder's list an element written from each of `sources`, in order (urd::append).
template<SequenceStore List, std::ranges::input_range Sources>
    requires Assigns<std::ranges::range_value_t<List>, std::ranges::range_reference_t<Sources>>
void extend(List& into, Sources&& sources)
{
    for (auto&& source : std::forward<Sources>(sources))
        urd::append(into, source);
}

/// Fills the builder `into` from the record `value` (urd::assign: each field from the record's of the same position).
template<typename T, typename C>
    requires(!PlainValue<T> && Assigns<builder<T, C>, data<T>>)
void fill(builder<T, C>& into, const data<T>& value)
{ urd::assign(into, value); }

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
