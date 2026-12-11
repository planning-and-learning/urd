// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// nanobind bindings of urd's graphs (urd/graphs.hpp): a graph class answers its members in Python, as urd's graph
// concepts say it has them. Values pass through nanobind's type casters, which the binding includes: a vertex as its
// type converts, edges as their numbers, ranges as lists (urd/python/ranges.hpp), a graph's data by reference into the
// graph, which it keeps alive (a graph without data has data of a type with one value, std::monostate, seen as None:
// nanobind/stl/variant.h).

#include "urd/graphs.hpp"
#include "urd/python/ranges.hpp"

#include <cstddef>
#include <nanobind/nanobind.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/variant.h>

namespace urd::python
{
namespace nb = nanobind;

/// Binds graph G's members on its class: num_vertices, vertices(), neighbours(v), out_degree(v), adjacent(u, v) and
/// vertex_value(v); an incidence and edge list graph adds num_edges, edges(), out_edges(v), edge(u, v), source(e),
/// target(e) and edge_value(e); an in-adjacency graph in_neighbours(v) and in_degree(v); a bidirectional graph
/// in_edges(v). A vertex or edge the graph does not have raises IndexError (the graph's std::out_of_range).
template<graph_like G>
void bind_graph(nb::class_<G>& cls)
{
    using namespace nb::literals;

    cls.def_prop_ro("num_vertices", &G::num_vertices)
        .def("vertices", &G::vertices)
        .def("neighbours", &G::neighbours, "vertex"_a)
        .def("out_degree", &G::out_degree, "vertex"_a)
        .def("adjacent", &G::adjacent, "source"_a, "target"_a)
        .def("vertex_value", &G::vertex_value, "vertex"_a, nb::rv_policy::reference_internal);
    if constexpr (incidence_graph<G> && edge_list_graph<G>)
        cls.def_prop_ro("num_edges", &G::num_edges)
            .def("edges", &G::edges)
            .def("out_edges", &G::out_edges, "vertex"_a)
            .def("edge", &G::edge, "source"_a, "target"_a)
            .def("source", &G::source, "edge"_a)
            .def("target", &G::target, "edge"_a)
            .def("edge_value", &G::edge_value, "edge"_a, nb::rv_policy::reference_internal);
    if constexpr (in_adjacency_graph<G>)
        cls.def("in_neighbours", &G::in_neighbours, "vertex"_a).def("in_degree", &G::in_degree, "vertex"_a);
    if constexpr (bidirectional_graph<G>)
        cls.def("in_edges", &G::in_edges, "vertex"_a);
}

}  // namespace urd::python
