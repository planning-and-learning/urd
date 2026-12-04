// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <concepts>
#include <cstddef>

namespace urd
{

// The graph concepts, after the Boost Graph Library's: what a graph offers, each a primitive of the containers that
// have it. Every urd graph is a vertex list with adjacency (graph_like) and has its vertices' and edges' data
// (vertex_value, edge_value; std::monostate where there is none); one that keeps edge lists numbers its edges and is an
// incidence and an edge list graph, rows of bits are not. A member given a vertex or edge the graph does not have throws
// std::out_of_range.

/// Vertices 0..n-1 (vertex_type, an index): how many, and each in increasing order.
template<typename G>
concept vertex_list_graph = requires(const G& graph) {
    typename G::vertex_type;
    { graph.num_vertices() } -> std::convertible_to<std::size_t>;
    graph.vertices();
};
/// Each vertex's neighbours: the targets of the edges leaving it.
template<typename G>
concept adjacency_graph = vertex_list_graph<G> && requires(const G& graph, typename G::vertex_type u) {
    graph.neighbours(u);
    { graph.out_degree(u) } -> std::convertible_to<std::size_t>;
};
/// Whether an edge leads from one vertex to another.
template<typename G>
concept adjacency_matrix = vertex_list_graph<G> && requires(const G& graph, typename G::vertex_type u) {
    { graph.adjacent(u, u) } -> std::convertible_to<bool>;
};
/// A graph: a vertex list with neighbours and adjacency.
template<typename G>
concept graph_like = adjacency_graph<G> && adjacency_matrix<G>;
/// Each vertex's in-neighbours: the sources of the edges entering it.
template<typename G>
concept in_adjacency_graph = adjacency_graph<G> && requires(const G& graph, typename G::vertex_type v) {
    graph.in_neighbours(v);
    { graph.in_degree(v) } -> std::convertible_to<std::size_t>;
};
/// Edges by number (std::size_t): the numbers of the edges leaving each vertex, and each edge's endpoints.
template<typename G>
concept incidence_graph = adjacency_graph<G> && requires(const G& graph, typename G::vertex_type u, std::size_t e) {
    graph.out_edges(u);
    { graph.source(e) } -> std::convertible_to<typename G::vertex_type>;
    { graph.target(e) } -> std::convertible_to<typename G::vertex_type>;
};
/// An incidence graph with the numbers of the edges entering each vertex.
template<typename G>
concept bidirectional_graph = incidence_graph<G> && in_adjacency_graph<G> && requires(const G& graph, typename G::vertex_type v) { graph.in_edges(v); };
/// Every edge by number, and its endpoints.
template<typename G>
concept edge_list_graph = vertex_list_graph<G> && requires(const G& graph, std::size_t e) {
    graph.edges();
    { graph.num_edges() } -> std::convertible_to<std::size_t>;
    { graph.source(e) } -> std::convertible_to<typename G::vertex_type>;
    { graph.target(e) } -> std::convertible_to<typename G::vertex_type>;
};
/// A graph that takes edges between its vertices (add_edge).
template<typename G>
concept edge_adding = requires(G& graph, typename G::vertex_type u) { graph.add_edge(u, u); };

/// A graph that grows: vertices and edges added.
template<typename G>
concept mutable_graph = vertex_list_graph<G> && edge_adding<G> && requires(G& graph) { graph.add_vertex(); };
/// A graph whose vertices fall into parts, numbered part after part.
template<typename G>
concept partitioned_graph = graph_like<G> && requires(const G& graph, typename G::vertex_type v, std::size_t p) {
    { graph.num_parts() } -> std::convertible_to<std::size_t>;
    { graph.part_of(v) } -> std::convertible_to<std::size_t>;
    graph.part(p);
};

/// A set of vertices of graph G.
template<typename Set, typename G>
concept vertex_set_of = requires(Set& set, const Set& read, typename G::vertex_type v) {
    set.insert(v);
    set.erase(v);
    set.clear();
    { read.contains(v) } -> std::convertible_to<bool>;
};

}  // namespace urd
