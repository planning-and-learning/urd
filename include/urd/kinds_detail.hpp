// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/index.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/graph_types.hpp"
#include "urd/key_range.hpp"
#include "urd/property_set.hpp"
#include "urd/registry/facts.hpp"
#include "urd/tags.hpp"
#include "urd/traits.hpp"
#include <array>
#include <boost/mp11.hpp>
#include <concepts>
#include <cstddef>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

namespace urd
{
namespace detail
{

/// A list of facets (urd/store/): what a kind's Store offers, each where its condition holds.
template<template<typename, typename, typename> class... Facets>
struct facet_list
{
};
/// Whether F is among the facets of a list.
template<template<typename, typename, typename> class F, typename List>
inline constexpr bool listed_facet = false;
template<template<typename, typename, typename> class F, template<typename, typename, typename> class... Fs>
inline constexpr bool listed_facet<F, facet_list<Fs...>> = (std::is_same_v<facet_list<F>, facet_list<Fs>> || ...);
/// Two facet lists joined in order (facets are templates, so boost::mp11::mp_append does not apply).
template<typename A, typename B>
struct join_facets;

template<template<typename, typename, typename> class... As, template<typename, typename, typename> class... Bs>
struct join_facets<facet_list<As...>, facet_list<Bs...>>
{
    using type = facet_list<As..., Bs...>;
};

/// The categories a kind's requests answer (urd/tags.hpp): its request format.
template<typename... Categories>
struct request_format
{
};

/// The facets urd's kinds offer, defined in urd/store/<facet>.hpp.
namespace facet
{
template<typename Derived, typename R, typename S>
class sizing;
template<typename Derived, typename R, typename S>
class iteration;
template<typename Derived, typename R, typename S>
class visiting;
template<typename Derived, typename R, typename S>
class equality;
template<typename Derived, typename R, typename S>
class ordering;
template<typename Derived, typename R, typename S>
class lookup;
template<typename Derived, typename R, typename S>
class ordered_lookup;
template<typename Derived, typename R, typename S>
class positions;
template<typename Derived, typename R, typename S>
class insertion_positions;
template<typename Derived, typename R, typename S>
class contiguous_data;
template<typename Derived, typename R, typename S>
class reserving;
template<typename Derived, typename R, typename S>
class insertion;
template<typename Derived, typename R, typename S>
class appending;
template<typename Derived, typename R, typename S>
class removal;
template<typename Derived, typename R, typename S>
class values_by_key;
template<typename Derived, typename R, typename S>
class set_algebra;
template<typename Derived, typename R, typename S>
class queue_access;
template<typename Derived, typename R, typename S>
class scopes;
template<typename Derived, typename R, typename S>
class layers;
template<typename Derived, typename R, typename S>
class indexes;
template<typename Derived, typename R, typename S>
class changes;
template<typename Derived, typename R, typename S>
class pool;
template<typename Derived, typename R, typename S>
class records;
template<typename Derived, typename R, typename S>
class slots;
template<typename Derived, typename R, typename S>
class grouping;
template<typename Derived, typename R, typename S>
class assigning;
template<typename Derived, typename R, typename S>
class multi_values;
template<typename Derived, typename R, typename S>
class entries;
template<typename Derived, typename R, typename S>
class inverse;
template<typename Derived, typename R, typename S>
class shape;
template<typename Derived, typename R, typename S>
class ends;
template<typename Derived, typename R, typename S>
class graph;
template<typename Derived, typename R, typename S>
class graph_building;
template<typename Derived, typename R, typename S>
class graph_removal;
template<typename Derived, typename R, typename S>
class graph_edges;
template<typename Derived, typename R, typename S>
class graph_parts;
}  // namespace facet

/// Which types play role Role in a Store's data: its element type, or for the order the ordered type and its
/// comparator.
template<typename Role, typename... Args>
struct plays
{
    using role = Role;
};

/// What every Store is, and what a kind is unless it says otherwise. A kind derives from it and restates what
/// differs: its own questions (asked before the common ones), its own facets (after the common ones), what a request
/// means, its rules.
struct any_kind
{
    /// The questions every kind's requests answer: how it stores, what it costs, how it is used.
    using common_format = request_format<referencing,
                                         layout,
                                         width,
                                         representation,
                                         threading,
                                         memory,
                                         clearing,
                                         scoping,
                                         layering,
                                         sharing,
                                         change,
                                         emptiness,
                                         position,
                                         comparison,
                                         workload,
                                         room>;
    /// The facets every kind's Store has, each where its condition holds.
    using common_facets = facet_list<facet::sizing,
                                     facet::equality,
                                     facet::ordering,
                                     facet::ordered_lookup,
                                     facet::contiguous_data,
                                     facet::reserving,
                                     facet::scopes,
                                     facet::layers,
                                     facet::shape,
                                     facet::ends>;

    using format = request_format<>;
    using facets = facet_list<>;

    /// What a request means beyond what it states: what its tags imply (urd::tag_defaults, implies: frozen means
    /// stable_refs).
    static constexpr property_set meaning(property_set stated)
    {
        auto result = stated;
        stated.for_each_listed<&category_table::implies>([&result](tag implied) { result.put(implied); });
        return result;
    }

    /// What it asks of its container: what it means, but for what the Store keeps itself (kept_by_store: a frozen
    /// Store's references stay put whatever holds it).
    static constexpr property_set asks(property_set meant)
    {
        auto result = meant;
        meant.for_each_listed<&category_table::kept_by_store>([&result](tag kept) { result.put(tag(kept.in, 0, kept.role)); });
        return result;
    }

    /// What it promises its container: what it means, and what its tags promise where it holds less (promises: a
    /// Store that stays nonempty never erases, so it only grows).
    static constexpr property_set promises(property_set meant)
    {
        auto result = meant;
        meant.for_each_listed<&category_table::promises>(
            [&result](tag promised)
            {
                if (!result.has(promised))
                    result.put(promised);
            });
        return result;
    }

    /// The page of the docs (docs/kinds/<page>.rst) and tables that describes a Store of it, by what it states.
    static constexpr std::string_view page(const property_set& /*stated*/) { return {}; }

    static constexpr bool well_formed(const property_set& /*stated*/) { return true; }

    static constexpr bool accepts_order_by(const property_set& stated) { return stated.has(order::sorted); }

    static constexpr bool changes_in_place(const property_set& /*row*/) { return true; }

    /// What a Store of it is built from besides its elements (spec S): nothing.
    template<typename S, typename From>
    static constexpr bool builds_from = false;
};

}  // namespace detail
}  // namespace urd

namespace urd
{
namespace detail
{

/// A kind Kind with its data: its elements, of type Element, and for a map its values, of type Mapped (else void).
/// What a request names derives from it (urd::set<K>, …) and adds its own names (key_type, value_type, mapped_type).
template<typename Kind, typename Element, typename Mapped = void>
struct data_of : Kind
{
    using kind = Kind;
    using element_types = boost::mp11::mp_list<Element>;
    using element_type = Element;
    /// What may be a Store (a row): a map's values, else its elements.
    using held_type = std::conditional_t<std::is_void_v<Mapped>, Element, Mapped>;
    /// What find takes, where the kind has lookup.
    using lookup_type = Element;
    /// What addresses its elements, where it has positions (operator[], at): a number.
    using position_type = std::size_t;
    /// What its order compares.
    using ordered_type = Element;
    /// Which of its types plays which role, ordered by Order: its elements are its elements and are ordered, a map's
    /// values are mapped (void elsewhere: no facts), what it holds are its rows, and its rows' elements (void where it
    /// holds no rows) are its row elements.
    template<typename Order>
    using played = boost::mp11::mp_list<plays<role::element, Element>,
                                        plays<role::mapped, Mapped>,
                                        plays<role::order, Element, Order>,
                                        plays<role::row, held_type>,
                                        plays<role::rows, held_type>,
                                        plays<role::row_element, typename held_as<held_type>::elements>>;
};

}  // namespace detail
}  // namespace urd

namespace urd
{
namespace detail
{

/// The questions a request of Kind answers (its own, then every kind's), and its Store's facets (every kind's, then
/// its own).
template<typename Kind>
using format_of = boost::mp11::mp_append<typename Kind::format, typename any_kind::common_format>;
template<typename Kind>
using facets_of = typename join_facets<typename any_kind::common_facets, typename Kind::facets>::type;

/// Whether a Store of Kind keeps its elements where they are put (it lists appending, as a sequence does), rather than
/// placing them by their value or key.
template<typename Kind>
inline constexpr bool appends = listed_facet<facet::appending, facets_of<Kind>>;

}  // namespace detail
}  // namespace urd
