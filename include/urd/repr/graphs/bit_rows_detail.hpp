// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/bits.hpp"
#include "urd/config.hpp"
#include "urd/graph_types.hpp"
#include "urd/memory.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/graphs/bit_matrix.hpp"
#include "urd/repr/graphs/graphs_fwd.hpp"
#include "urd/repr/graphs/part_rows.hpp"
#include "urd/repr/pools/pools.hpp"
#include "urd/repr/values/dense_set.hpp"
#include "urd/store.hpp"
#include "urd/traits.hpp"

#include <cstddef>
#include <variant>
#include <vector>

namespace urd::detail
{

template<bool Partitioned, bool Undirected, bool InRows, typename S>
struct representation_of<bit_rows_decl<Partitioned, Undirected, InRows>, S>
{
    static_assert(std::same_as<typename S::edge_value_type, std::monostate> && std::same_as<typename S::vertex_value_type, std::monostate>,
                  "urd::graph: rows of bits hold no data: graph<V> without E and D");
    using type = repr::BitRows<typename S::vertex_type, Partitioned, Undirected, InRows>;
};

}  // namespace urd::detail
