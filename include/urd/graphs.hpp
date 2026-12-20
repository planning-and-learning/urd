// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// Operations on any graph, written once from its primitives, which a graph that does better overrides (the brokkr
// coding rule "Derived operations"): an overload for the default, and one constrained by the properties that promise
// better. A graph is anything with vertices and neighbours (graph_like): a Store of urd::graph<V, E>, or a graph of one's
// own, such as one that generates its successors. What a graph's neighbours are combined with are sets of vertices
// (Stores of urd::set<V>), never bits: where the graph keeps rows of bits (constant_adjacency) and the set is dense (a
// bitset, over a window of keys or not: urd::key_range), the overrides combine them a word at a time inside urd, so that
// an operation on part p costs the part's words, as hand-written rows of bits do. The defaults are in urd::detail, so
// that tests compare each override with them.

#include "urd/elements/requirements.hpp"
#include "urd/graph_types.hpp"
#include "urd/graphs_concepts.hpp"
#include "urd/graphs_detail.hpp"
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

/// An edge as a walk over a graph hands it out: its endpoints and its number (`none` where the graph numbers no edges).
template<typename V>
struct Edge
{
    static constexpr auto none = std::numeric_limits<std::size_t>::max();

    V source {};
    V target {};
    std::size_t id = none;

    friend bool operator==(const Edge&, const Edge&) = default;
};

/// The edges leaving `u`, as Edge: from their numbers in an incidence graph, else from its neighbours.
template<adjacency_graph G>
[[nodiscard]] auto out_edges_of(const G& graph, typename G::vertex_type u)
{
    using V = typename G::vertex_type;
    if constexpr (incidence_graph<G>)
        return graph.out_edges(u) | std::views::transform([u, g = &graph](std::size_t e) { return Edge<V> { u, g->target(e), e }; });
    else
        return graph.neighbours(u) | std::views::transform([u](V v) { return Edge<V> { u, v }; });
}

/// Sets `into` to the neighbours of v in part p, or to all of v's neighbours.
template<partitioned_graph G, vertex_set_of<G> Set>
void copy_neighbours(const G& graph, typename G::vertex_type v, std::size_t p, Set& into)
{ detail::copy_neighbours_by_iteration(graph, v, p, into); }

template<partitioned_graph G, vertex_set_of<G> Set>
    requires detail::by_words<G, Set>
void copy_neighbours(const G& graph, typename G::vertex_type v, std::size_t p, Set& into)
{
    detail::for_each_row(graph,
                         v,
                         p,
                         p + 1,
                         into,
                         [](auto& set, auto words, std::size_t first, std::size_t bits) { detail::dense_words::assign(set, words, first, bits); });
}

template<graph_like G, vertex_set_of<G> Set>
void copy_neighbours(const G& graph, typename G::vertex_type v, Set& into)
{ detail::copy_neighbours_by_iteration(graph, v, into); }

template<graph_like G, vertex_set_of<G> Set>
    requires detail::by_words<G, Set>
void copy_neighbours(const G& graph, typename G::vertex_type v, Set& into)
{
    into.clear();
    detail::for_each_row(graph,
                         v,
                         0,
                         detail::row_parts(graph),
                         into,
                         [](auto& set, auto words, std::size_t first, std::size_t bits) { detail::dense_words::unite(set, words, first, bits); });
}

/// Keeps in `into` only the neighbours of v in part p, or only v's neighbours.
template<partitioned_graph G, vertex_set_of<G> Set>
void intersect_neighbours(const G& graph, typename G::vertex_type v, std::size_t p, Set& into)
{ detail::intersect_neighbours_by_iteration(graph, v, p, into); }

template<partitioned_graph G, vertex_set_of<G> Set>
    requires detail::by_words<G, Set>
void intersect_neighbours(const G& graph, typename G::vertex_type v, std::size_t p, Set& into)
{
    detail::for_each_row(graph,
                         v,
                         p,
                         p + 1,
                         into,
                         [](auto& set, auto words, std::size_t first, std::size_t bits) { detail::dense_words::intersect(set, words, first, bits); });
}

template<graph_like G, vertex_set_of<G> Set>
void intersect_neighbours(const G& graph, typename G::vertex_type v, Set& into)
{ detail::intersect_neighbours_by_iteration(graph, v, into); }

template<graph_like G, vertex_set_of<G> Set>
    requires detail::by_words<G, Set>
void intersect_neighbours(const G& graph, typename G::vertex_type v, Set& into)
{
    // The parts are disjoint windows of keys that cover every vertex: each keeps those of its keys its row has.
    detail::for_each_row(graph,
                         v,
                         0,
                         detail::row_parts(graph),
                         into,
                         [](auto& set, auto words, std::size_t first, std::size_t bits) { detail::dense_words::intersect_within(set, words, first, bits); });
}

/// Sets `into` to the vertices of `from` that are neighbours of v in part p, or neighbours of v at all: the step of a
/// clique search, candidates narrowed by the vertex chosen, without copying them first. `from` may be `into`.
template<partitioned_graph G, vertex_set_of<G> Set>
void intersect_neighbours(const G& graph, typename G::vertex_type v, std::size_t p, const Set& from, Set& into)
{ detail::intersect_neighbours_by_iteration(graph, v, p, from, into); }

template<partitioned_graph G, vertex_set_of<G> Set>
    requires detail::by_words<G, Set>
void intersect_neighbours(const G& graph, typename G::vertex_type v, std::size_t p, const Set& from, Set& into)
{
    const auto& rows = repr::graphs::rows_of(graph);
    detail::dense_words::assign_common(detail::store_access::representation(into),
                                       detail::store_access::representation(from),
                                       detail::graph_rows::row(rows, v, p).blocks(),
                                       detail::graph_rows::first_of(rows, p),
                                       detail::graph_rows::size_of(rows, p));
}

template<graph_like G, vertex_set_of<G> Set>
void intersect_neighbours(const G& graph, typename G::vertex_type v, const Set& from, Set& into)
{ detail::intersect_neighbours_by_iteration(graph, v, from, into); }

template<graph_like G, vertex_set_of<G> Set>
    requires detail::by_words<G, Set>
void intersect_neighbours(const G& graph, typename G::vertex_type v, const Set& from, Set& into)
{
    if (&from != &into)
        into = from;
    intersect_neighbours(graph, v, into);
}

/// Removes from `into` the neighbours of v in part p, or all of v's neighbours.
template<partitioned_graph G, vertex_set_of<G> Set>
void subtract_neighbours(const G& graph, typename G::vertex_type v, std::size_t p, Set& into)
{ detail::subtract_neighbours_by_iteration(graph, v, p, into); }

template<partitioned_graph G, vertex_set_of<G> Set>
    requires detail::by_words<G, Set>
void subtract_neighbours(const G& graph, typename G::vertex_type v, std::size_t p, Set& into)
{
    detail::for_each_row(graph,
                         v,
                         p,
                         p + 1,
                         into,
                         [](auto& set, auto words, std::size_t first, std::size_t bits) { detail::dense_words::subtract(set, words, first, bits); });
}

template<graph_like G, vertex_set_of<G> Set>
void subtract_neighbours(const G& graph, typename G::vertex_type v, Set& into)
{ detail::subtract_neighbours_by_iteration(graph, v, into); }

template<graph_like G, vertex_set_of<G> Set>
    requires detail::by_words<G, Set>
void subtract_neighbours(const G& graph, typename G::vertex_type v, Set& into)
{
    detail::for_each_row(graph,
                         v,
                         0,
                         detail::row_parts(graph),
                         into,
                         [](auto& set, auto words, std::size_t first, std::size_t bits) { detail::dense_words::subtract(set, words, first, bits); });
}

/// How many neighbours v has in part p.
template<partitioned_graph G>
std::size_t degree_in(const G& graph, typename G::vertex_type v, std::size_t p)
{
    std::size_t result = 0;
    for (const auto w : graph.neighbours(v))
        result += graph.part_of(w) == p ? 1U : 0U;
    return result;
}

template<partitioned_graph G>
    requires has<G, constant_adjacency>
std::size_t degree_in(const G& graph, typename G::vertex_type v, std::size_t p)
{ return detail::graph_rows::row(repr::graphs::rows_of(graph), v, p).count(); }

/// Calls f on each neighbour of v in part p, or of all of v's neighbours, that `among` holds (the vertices still live,
/// say): in increasing order where they combine a word at a time.
template<partitioned_graph G, vertex_set_of<G> Set, typename F>
void for_each_neighbour_in(const G& graph, typename G::vertex_type v, std::size_t p, const Set& among, F f)
{ detail::for_each_neighbour_in_by_iteration(graph, v, p, among, std::move(f)); }

template<partitioned_graph G, vertex_set_of<G> Set, typename F>
    requires detail::by_words<G, Set>
void for_each_neighbour_in(const G& graph, typename G::vertex_type v, std::size_t p, const Set& among, F f)
{
    detail::for_each_row(graph,
                         v,
                         p,
                         p + 1,
                         among,
                         [&f](const auto& set, auto words, std::size_t first, std::size_t bits)
                         { detail::dense_words::for_each_common(set, words, first, bits, f); });
}

template<graph_like G, vertex_set_of<G> Set, typename F>
void for_each_neighbour_in(const G& graph, typename G::vertex_type v, const Set& among, F f)
{ detail::for_each_neighbour_in_by_iteration(graph, v, among, std::move(f)); }

template<graph_like G, vertex_set_of<G> Set, typename F>
    requires detail::by_words<G, Set>
void for_each_neighbour_in(const G& graph, typename G::vertex_type v, const Set& among, F f)
{
    detail::for_each_row(graph,
                         v,
                         0,
                         detail::row_parts(graph),
                         among,
                         [&f](const auto& set, auto words, std::size_t first, std::size_t bits)
                         { detail::dense_words::for_each_common(set, words, first, bits, f); });
}

/// Makes every vertex of part p adjacent to every vertex of part q (another part): an edge from each to each. Where
/// the graph keeps rows of bits, each one's row into the other part is filled, a word at a time.
template<partitioned_graph G>
void connect_parts(G& graph, std::size_t p, std::size_t q)
{
    for (const auto u : graph.part(p))
        for (const auto v : graph.part(q))
            graph.add_edge(u, v);
}

template<partitioned_graph G>
    requires(has<G, constant_adjacency> && edge_adding<G>)
void connect_parts(G& graph, std::size_t p, std::size_t q)
{ detail::graph_rows::connect_parts(repr::graphs::rows_of(graph), p, q); }

/// The graph To (a Store of urd::graph<V, E, D>, frozen say) with the vertices and edges of `graph`, their data and its
/// parts where both have them: from its edges (an edge list graph), in the order of their numbers, so that they keep
/// them where none was removed, or from its rows where both keep rows of bits of one shape, equal rows stored once.
template<typename To, edge_list_graph G>
To freeze(const G& graph)
{
    const auto same = [](auto v) { return std::optional(index_of<typename G::vertex_type>::to_index(v)); };
    const auto count = detail::vertex_bound(graph);
    const auto edges = detail::edges_of<To>(graph, same);
    const auto values = detail::vertex_values_of<To>(graph, same);
    const auto sizes = detail::part_sizes(graph);
    return To(typename container_traits<To>::graph_data_type { count, edges, sizes, values });
}

template<typename To, graph_like G>
    requires detail::same_rows<To, G>
To freeze(const G& graph)
{ return To(graph); }

/// The graph To on the vertices `keep` holds, with the edges between them and their data: the vertices numbered in
/// increasing order, so part after part, each part keeping its place (empty where none of it is kept), the edges in the
/// order of their numbers. From its edges (an edge list graph), or where both keep rows of bits of one shape and `keep`
/// is dense, each kept vertex's rows masked by `keep` a word at a time, or where `keep` holds every vertex, the rows
/// copied whole.
template<typename To, edge_list_graph G, vertex_set_of<G> Set>
To induced(const G& graph, const Set& keep)
{
    using V = typename G::vertex_type;
    auto number = std::vector<std::optional<std::size_t>>(detail::vertex_bound(graph));
    auto sizes = std::vector<std::size_t>(detail::part_sizes(graph).size(), 0);
    std::size_t next = 0;
    for (const auto v : graph.vertices())
        if (keep.contains(v))
        {
            number[index_of<V>::to_index(v)] = next++;
            detail::count_in_part(graph, v, sizes);
        }
    const auto renumber = [&number](V v) { return number[index_of<V>::to_index(v)]; };
    const auto edges = detail::edges_of<To>(graph, renumber);
    const auto values = detail::vertex_values_of<To>(graph, renumber);
    return To(typename container_traits<To>::graph_data_type { next, edges, sizes, values });
}

template<typename To, graph_like G, vertex_set_of<G> Set>
    requires(detail::same_rows<To, G> && detail::by_words<G, Set>)
To induced(const G& graph, const Set& keep)
{
    using V = typename G::vertex_type;
    const auto& rows = repr::graphs::rows_of(graph);
    if (keep.size() == rows.num_vertices())  // all of it: its rows as they are
        return freeze<To>(graph);
    auto number = std::vector<std::size_t>(rows.num_vertices(), 0);
    auto sizes = std::vector<std::size_t>(rows.num_parts(), 0);
    std::size_t next = 0;
    for (const auto v : keep)
    {
        number[index_of<V>::to_index(v)] = next++;
        ++sizes[rows.part_of(v)];
    }
    using Kept = repr::BitMatrix<V, has<G, partitioned>, has<G, undirected>, has<To, bidirectional> && !has<G, undirected>>;
    auto kept = Kept(graph_data<std::pair<V, V>> { next, {}, has<G, partitioned> ? sizes : std::vector<std::size_t>() });
    const auto renumbered = [&number](V v) { return index_of<V>::from_index(number[index_of<V>::to_index(v)]); };
    for (const auto u : keep)
        detail::for_each_row(graph,
                             u,
                             0,
                             rows.num_parts(),
                             keep,
                             [&](const auto& set, auto words, std::size_t first, std::size_t bits)
                             { detail::dense_words::for_each_common(set, words, first, bits, [&](V w) { kept.add_edge(renumbered(u), renumbered(w)); }); });
    return To(std::as_const(kept));
}

}  // namespace urd
