// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/graphs_concepts.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/graph_types.hpp"
#include "urd/repr/graphs/bit_matrix.hpp"
#include "urd/repr/graphs/part_rows.hpp"
#include "urd/repr/values/dense_set.hpp"
#include "urd/store.hpp"
#include "urd/tags.hpp"
#include "urd/traits.hpp"
#include <algorithm>
#include <concepts>
#include <cstddef>
#include <limits>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace urd
{
namespace detail
{

/// Whether G keeps rows of bits and Set the words of a bitset: then they combine a word at a time.
template<typename G, typename Set>
concept by_words = has<G, constant_adjacency> && is_store<Set> && has<typename Set::representation, dense, canonical>;

/// Calls f(dense set, words, first, bits) for the row of `v` in each part from `first_part` to before `last_part`: the
/// container of `set`, a span of the row's words, the index of the part's first vertex, and how many vertices it has.
template<typename G, typename Set, typename F>
void for_each_row(const G& graph, typename G::vertex_type v, std::size_t first_part, std::size_t last_part, Set& set, F f)
{
    const auto& rows = repr::graphs::rows_of(graph);
    auto& words = store_access::representation(set);
    for (auto p = first_part; p < last_part; ++p)
        f(words, graph_rows::row(rows, v, p).blocks(), graph_rows::first_of(rows, p), graph_rows::size_of(rows, p));
}

/// All the parts a graph's rows have (one where it is not partitioned).
template<typename G>
std::size_t row_parts(const G& graph)
{ return repr::graphs::rows_of(graph).num_parts(); }

// The defaults, from neighbours and adjacent.

template<partitioned_graph G, vertex_set_of<G> Set>
void copy_neighbours_by_iteration(const G& graph, typename G::vertex_type v, std::size_t p, Set& into)
{
    into.clear();
    for (const auto w : graph.neighbours(v))
        if (graph.part_of(w) == p)
            into.insert(w);
}

template<graph_like G, vertex_set_of<G> Set>
void copy_neighbours_by_iteration(const G& graph, typename G::vertex_type v, Set& into)
{
    into.clear();
    for (const auto w : graph.neighbours(v))
        into.insert(w);
}

/// Removes from `into` each vertex `keep(w)` says no to.
template<typename Set, typename Keep>
void keep_only(Set& into, Keep keep)
{
    auto dropped = std::vector<std::ranges::range_value_t<Set>>();
    for (const auto w : into)
        if (!keep(w))
            dropped.push_back(w);
    for (const auto w : dropped)
        into.erase(w);
}

template<partitioned_graph G, vertex_set_of<G> Set>
void intersect_neighbours_by_iteration(const G& graph, typename G::vertex_type v, std::size_t p, Set& into)
{
    keep_only(into, [&](auto w) { return graph.part_of(w) == p && graph.adjacent(v, w); });
}

template<graph_like G, vertex_set_of<G> Set>
void intersect_neighbours_by_iteration(const G& graph, typename G::vertex_type v, Set& into)
{
    keep_only(into, [&](auto w) { return graph.adjacent(v, w); });
}

template<partitioned_graph G, vertex_set_of<G> Set>
void intersect_neighbours_by_iteration(const G& graph, typename G::vertex_type v, std::size_t p, const Set& from, Set& into)
{
    if (&from == &into)
        return intersect_neighbours_by_iteration(graph, v, p, into);
    into.clear();
    for (const auto w : from)
        if (graph.part_of(w) == p && graph.adjacent(v, w))
            into.insert(w);
}

template<graph_like G, vertex_set_of<G> Set>
void intersect_neighbours_by_iteration(const G& graph, typename G::vertex_type v, const Set& from, Set& into)
{
    if (&from == &into)
        return intersect_neighbours_by_iteration(graph, v, into);
    into.clear();
    for (const auto w : from)
        if (graph.adjacent(v, w))
            into.insert(w);
}

template<partitioned_graph G, vertex_set_of<G> Set>
void subtract_neighbours_by_iteration(const G& graph, typename G::vertex_type v, std::size_t p, Set& into)
{
    for (const auto w : graph.neighbours(v))
        if (graph.part_of(w) == p)
            into.erase(w);
}

template<graph_like G, vertex_set_of<G> Set>
void subtract_neighbours_by_iteration(const G& graph, typename G::vertex_type v, Set& into)
{
    for (const auto w : graph.neighbours(v))
        into.erase(w);
}

template<partitioned_graph G>
std::size_t degree_in_by_iteration(const G& graph, typename G::vertex_type v, std::size_t p)
{
    std::size_t result = 0;
    for (const auto w : graph.neighbours(v))
        result += graph.part_of(w) == p ? 1U : 0U;
    return result;
}

template<partitioned_graph G, vertex_set_of<G> Set, typename F>
void for_each_neighbour_in_by_iteration(const G& graph, typename G::vertex_type v, std::size_t p, const Set& among, F f)
{
    for (const auto w : graph.neighbours(v))
        if (graph.part_of(w) == p && among.contains(w))
            f(w);
}

template<graph_like G, vertex_set_of<G> Set, typename F>
void for_each_neighbour_in_by_iteration(const G& graph, typename G::vertex_type v, const Set& among, F f)
{
    for (const auto w : graph.neighbours(v))
        if (among.contains(w))
            f(w);
}

/// The sizes of a graph's parts: none where it has none.
template<partitioned_graph G>
std::vector<std::size_t> part_sizes(const G& graph)
{
    auto result = std::vector<std::size_t>();
    for (std::size_t p = 0; p < graph.num_parts(); ++p)
        result.push_back(static_cast<std::size_t>(std::ranges::distance(graph.part(p))));
    return result;
}

template<graph_like G>
    requires(!partitioned_graph<G>)
std::vector<std::size_t> part_sizes(const G& /*graph*/)
{ return {}; }

/// Counts `v` in its part's size, where the graph has parts.
template<partitioned_graph G>
void count_in_part(const G& graph, typename G::vertex_type v, std::vector<std::size_t>& sizes)
{ ++sizes[graph.part_of(v)]; }

template<graph_like G>
    requires(!partitioned_graph<G>)
void count_in_part(const G& /*graph*/, typename G::vertex_type /*v*/, std::vector<std::size_t>& /*sizes*/)
{
}

/// One past a graph's last vertex (its vertices may have holes where some were removed).
template<graph_like G>
std::size_t vertex_bound(const G& graph)
{
    std::size_t result = 0;
    for (const auto v : graph.vertices())
        result = std::max(result, index_of<typename G::vertex_type>::to_index(v) + 1);
    return result;
}

/// Every edge of `graph` as To takes it (urd::graph_input_edge), its endpoints renumbered by `number` (an optional
/// index; none: left out), with its data, in the order of their numbers: so they keep their numbers where none is left
/// out or was removed.
template<typename To, edge_list_graph G, typename Number>
auto edges_of(const G& graph, Number number)
{
    using W = typename container_traits<To>::vertex_type;
    auto result = std::vector<typename container_traits<To>::edge_input_type>();
    for (const auto e : graph.edges())
        if (const auto from = number(graph.source(e)))
            if (const auto to = number(graph.target(e)))
                result.emplace_back(index_of<W>::from_index(*from), index_of<W>::from_index(*to), graph.edge_value(e));
    return result;
}

/// The data of the vertices of `graph` that To keeps (`number`, an optional index; none: left out), in the order of
/// their numbers, which increase with the vertices.
template<typename To, graph_like G, typename Number>
auto vertex_values_of(const G& graph, Number number)
{
    auto result = std::vector<typename container_traits<To>::vertex_value_type>();
    for (const auto v : graph.vertices())
        if (number(v))
            result.push_back(graph.vertex_value(v));
    return result;
}

/// Whether graph To holds rows of bits shaped as G's: then one is built from the other's rows.
template<typename To, typename G>
concept same_rows = has<To, constant_adjacency> && has<G, constant_adjacency> && (has<To, partitioned> == has<G, partitioned>)
                    && (has<To, undirected> == has<G, undirected>) && (!has<To, bidirectional> || has<G, bidirectional> || has<G, undirected>);

}  // namespace detail
}  // namespace urd
