// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// The kinds of Store. A kind is a struct: its name, the questions its requests answer (format), its Store's interface
// (facets), what a request of it means, and its rules. It derives from detail::any_kind, which says what every Store
// is, and states only what differs; generic code reads the members and makes no choice. A request names its kind as a
// template over its element types (set<K>, map<K, V>, sequence<V>, …): the kind with its data. A kind added outside urd
// is a struct and a template like these; its containers are added by specializing urd::detail::declarations_of
// (urd/registry/declarations.hpp).

#include "urd/elements/index.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/graph_types.hpp"
#include "urd/key_range.hpp"
#include "urd/kinds_detail.hpp"
#include "urd/property_set.hpp"
#include "urd/registry/facts.hpp"
#include "urd/store_decl.hpp"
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

using detail::property_set;

/// Keys in disjoint classes, reached by merge and find.
struct partition_kind : detail::any_kind
{
    static constexpr std::string_view name = "partition";

    static constexpr std::string_view page(const property_set& /*stated*/) { return "partitions"; }

    using format = detail::request_format<order, uniqueness, keys, grouping>;
    using facets = detail::facet_list<detail::facet::grouping>;

    /// Its keys fall into classes.
    static constexpr property_set meaning(property_set stated) { return any_kind::meaning(stated.put(grouping::partition)); }
};

/// Values reached by their front or top: by arrival, first in first out (fifo) or last in first out (lifo), or by
/// priority (by_priority: the top is the least by the order, order_by<C>, else urd::Less). Visited in no order
/// urd reads.
struct queue_kind : detail::any_kind
{
    static constexpr std::string_view name = "queue";

    static constexpr std::string_view page(const property_set& /*stated*/) { return "queues"; }

    using format = detail::request_format<order, uniqueness, access, handling, priority>;
    using facets = detail::facet_list<detail::facet::visiting, detail::facet::queue_access>;

    /// A queue is reached somehow (fifo, lifo or by_priority); monotone_priority is a promise of one reached by priority.
    static constexpr bool well_formed(const property_set& stated)
    { return stated.get<access>() != access::none && (!stated.has(priority::monotone_priority) || stated.has(access::by_priority)); }

    /// Its order, by priority.
    static constexpr bool accepts_order_by(const property_set& stated) { return stated.has(access::by_priority); }
};

/// Values interned by handle, each distinct one once: rows (a range each, by row) or records and values (one each,
/// by index; records copied as bytes can be stored flat).
struct pool_kind : detail::any_kind
{
    static constexpr std::string_view name = "pool";

    /// Records stored flat have a page of their own.
    static constexpr std::string_view page(const property_set& stated) { return stated.has(packing::flat) ? "records" : "pools"; }

    using format = detail::request_format<order, uniqueness, keys, handling, packing, indexing, branching>;
    using facets = detail::facet_list<detail::facet::records, detail::facet::pool, detail::facet::indexes>;

    /// Only rows stored as trees have nodes to branch.
    static constexpr bool well_formed(const property_set& stated)
    { return any_kind::well_formed(stated) && (stated.get<branching>() == branching::none || stated.has(sharing::structural_sharing)); }

    /// Each distinct value once, by handle.
    static constexpr property_set meaning(property_set stated) { return any_kind::meaning(stated.put(handling::handles).put(uniqueness::unique)); }
};

/// Values in slots, by handle.
struct slots_kind : detail::any_kind
{
    static constexpr std::string_view name = "slots";

    /// Records stored flat have a page of their own.
    static constexpr std::string_view page(const property_set& stated) { return stated.has(packing::flat) ? "records" : "pools"; }

    using format = detail::request_format<order, uniqueness, keys, handling, keying>;
    using facets = detail::facet_list<detail::facet::slots>;

    /// Its values are reached by handle.
    static constexpr property_set meaning(property_set stated) { return any_kind::meaning(stated.put(handling::handles)); }
};

/// A value per key, or several (multi): without multi, each key once.
struct map_kind : detail::any_kind
{
    static constexpr std::string_view name = "map";

    static constexpr std::string_view page(const property_set& /*stated*/) { return "maps"; }

    using format = detail::request_format<order, uniqueness, keys, direction, multiplicity>;
    using facets = detail::facet_list<detail::facet::iteration,
                                      detail::facet::lookup,
                                      detail::facet::positions,
                                      detail::facet::insertion,
                                      detail::facet::removal,
                                      detail::facet::values_by_key,
                                      detail::facet::multi_values,
                                      detail::facet::entries,
                                      detail::facet::inverse>;

    /// Without multi, each key once.
    static constexpr property_set meaning(property_set stated)
    {
        if (!stated.has(multiplicity::multi))
            stated.put(uniqueness::unique);
        return any_kind::meaning(stated);
    }

    /// Positions are a multimap's: a map with each key once is reached by key (at, []), which positions would name
    /// again.
    static constexpr bool well_formed(const property_set& stated) { return !stated.has(position::positional) || stated.has(multiplicity::multi); }

    static constexpr bool changes_in_place(const property_set& /*row*/) { return false; }
};

/// Keys, each once; with positions it numbers its keys as they come (an interner), unless it asks for another order.
struct set_kind : detail::any_kind
{
    static constexpr std::string_view name = "set";

    static constexpr std::string_view page(const property_set& /*stated*/) { return "sets"; }

    using format = detail::request_format<order, uniqueness, keys>;
    using facets = detail::facet_list<detail::facet::iteration,
                                      detail::facet::lookup,
                                      detail::facet::insertion_positions,
                                      detail::facet::insertion,
                                      detail::facet::removal,
                                      detail::facet::set_algebra>;

    /// Each key once; with positions and no order, numbered as they come.
    static constexpr property_set meaning(property_set stated)
    {
        stated.put(uniqueness::unique);
        if (stated.has(position::positional) && stated.get<order>() == order::none)
            stated.put(order::insertion_ordered);
        return any_kind::meaning(stated);
    }

    /// A set of dense keys is bits, set and cleared in place.
    static constexpr bool changes_in_place(const property_set& row) { return row.has(uniqueness::unique) && row.has(keys::dense); }

    /// A dense set is built from the window its keys lie in (urd::key_range), whose words it keeps.
    template<typename S, typename From>
    static constexpr bool builds_from = std::same_as<From, key_range<typename S::element_type>>;
};

/// Values kept by value, in order, duplicates kept unless unique.
struct multiset_kind : detail::any_kind
{
    static constexpr std::string_view name = "multiset";

    static constexpr std::string_view page(const property_set& /*stated*/) { return "sequences"; }

    using format = detail::request_format<order, uniqueness, keys, multiplicity>;
    using facets =
        detail::facet_list<detail::facet::iteration, detail::facet::lookup, detail::facet::positions, detail::facet::insertion, detail::facet::removal>;

    /// Its elements have positions.
    static constexpr property_set meaning(property_set stated) { return any_kind::meaning(stated.put(position::positional)); }

    static constexpr bool changes_in_place(const property_set& /*row*/) { return false; }
};

/// Values by position.
struct sequence_kind : detail::any_kind
{
    static constexpr std::string_view name = "sequence";

    static constexpr std::string_view page(const property_set& /*stated*/) { return "sequences"; }

    using format = detail::request_format<order, keys, shape, packing>;
    using facets =
        detail::facet_list<detail::facet::iteration, detail::facet::positions, detail::facet::appending, detail::facet::assigning, detail::facet::removal>;

    /// Its elements have positions; appended from several threads, they never move (what another thread reads stays
    /// where it is); packed flat (a stored record's list), they are one array.
    static constexpr property_set meaning(property_set stated)
    {
        stated = stated.put(position::positional);
        if (stated.has(threading::concurrent))
            stated = stated.put(referencing::stable_refs);
        if (stated.has(packing::flat))
            stated = stated.put(layout::contiguous);
        return any_kind::meaning(stated);
    }

    /// Rows of a fixed shape are built from their lengths (urd::row_lengths), or for rows of rows, each row's shape.
    template<typename S, typename From>
    static constexpr bool builds_from = S::urd_properties.has(shape::fixed_shape);
};

/// Vertices 0..n-1 and edges between them. Edges are numbered where it keeps edge lists (all but rows of bits,
/// constant_adjacency): in the order they were given, as added while it grows or as listed when it is built, and the numbers stay. partitioned: its
/// vertices fall into parts, numbered part after part, with no edge inside a part.
struct graph_kind : detail::any_kind
{
    static constexpr std::string_view name = "graph";

    static constexpr std::string_view page(const property_set& /*stated*/) { return "graphs"; }

    using format = detail::request_format<direction, multiplicity, grouping, symmetry, adjacency, endpoints>;
    using facets = detail::
        facet_list<detail::facet::graph, detail::facet::graph_building, detail::facet::graph_removal, detail::facet::graph_edges, detail::facet::graph_parts>;
    /// A graph is built from its vertex count, its edges and, partitioned, its parts (urd::graph_data), or from a
    /// graph of rows of bits (constant_adjacency), whose rows it copies.
    template<typename S, typename From>
    static constexpr bool builds_from =
        graph_data_for<From, typename S::vertex_type, typename S::edge_value_type, typename S::vertex_value_type> || has<From, constant_adjacency>;
};

/// urd's kinds: what its tables list.
using kinds = boost::mp11::mp_list<set_kind, map_kind, multiset_kind, sequence_kind, queue_kind, pool_kind, slots_kind, partition_kind, graph_kind>;

// What a request names first: its kind, with its element types.

/// Keys of type K, each once.
template<typename K>
struct set : detail::data_of<set_kind, K>
{
    using key_type = K;
};

/// A value of type V per key of type K: its elements are its keys, and it holds key and value pairs.
template<typename K, typename V>
struct map : detail::data_of<map_kind, K, V>
{
    using element_types = boost::mp11::mp_list<K, V>;
    using key_type = K;
    using mapped_type = V;
    using element_type = std::pair<const K, V>;
};

/// Values of type V kept by value, in order.
template<typename V>
struct multiset : detail::data_of<multiset_kind, V>
{
    using value_type = V;
};

/// Values of type V by position, addressed by P: a number, or an index (urd::index<T>, any key urd::index_of maps to
/// 0..n-1), so that a sequence parallel to the Ts a Store numbers is reached by their indices. P names no presence: a
/// sequence holds an element at every position below its size.
template<typename V, typename P>
struct sequence : detail::data_of<sequence_kind, V>
{
    static_assert(indexable<P>, "urd::sequence<V, P>: P addresses positions 0..n-1 (urd::index_of<P>)");
    using value_type = V;
    using position_type = P;
};

/// Values of type V reached by their front or top.
template<typename V>
struct queue : detail::data_of<queue_kind, V>
{
    using value_type = V;
};

/// Values of type V interned by handle, each distinct one once. H is the handle insert hands out: an urd::index, of V
/// by default, of any type where the pool names it (a pool of urd::data<T> handing out index<T>). Pools that number
/// their values serve it; a tree pool, whose handle is its own (a root and a size), serves only the default.
template<typename V, typename H>
struct pool : detail::data_of<pool_kind, V>
{
    static_assert(Key<H> && H::single, "urd::pool<V, H>: H, the handle a pool hands out, is an urd::index");
    using value_type = V;
    using handle_type = H;
};

/// Values of type V in slots, by handle.
template<typename V>
struct slots : detail::data_of<slots_kind, V>
{
    using value_type = V;
};

/// Keys of type K in disjoint classes.
template<typename K>
struct partition : detail::data_of<partition_kind, K>
{
    using key_type = K;
};

/// Vertices of type V (an index: urd::index_of maps it to 0..n-1), each with data of type D, and edges between them,
/// each with data of type E; std::monostate, a type with one value, where they carry none (urd/graph_types.hpp). Its
/// elements are its vertices; it is built from edges (urd::input_edge_of), with the vertices' data (graph_data).
template<typename V, typename E, typename D>
struct graph : detail::data_of<graph_kind, V, E>
{
    /// Its types as written: trailing defaults left out (graph<V>, graph<V, E>).
    using element_types = std::conditional_t<!std::same_as<D, std::monostate>,
                                             boost::mp11::mp_list<V, E, D>,
                                             std::conditional_t<!std::same_as<E, std::monostate>, boost::mp11::mp_list<V, E>, boost::mp11::mp_list<V>>>;
    using vertex_type = V;
    using edge_value_type = E;
    using vertex_value_type = D;
    using edge_input_type = graph_input_edge<V, E>;
    using graph_data_type = graph_data<edge_input_type, D>;
};

/// Whether a request of kind Kind contradicts itself, whatever container would hold it: by its kind's rule, and
/// order_by<C> where its kind orders by nothing it asks for. Anything else no container serves fails in the registry.
template<typename Kind>
constexpr bool well_formed(const property_set& stated)
{ return Kind::well_formed(stated) && (!stated.has(comparison::given) || Kind::accepts_order_by(stated)); }

}  // namespace urd
