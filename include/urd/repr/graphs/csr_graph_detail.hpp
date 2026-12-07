// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/requirements.hpp"
#include "urd/graph_types.hpp"
#include "urd/memory.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/graphs/edge_values.hpp"
#include "urd/repr/graphs/graphs_fwd.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <numeric>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <vector>

namespace urd::detail
{

template<bool InEdges, typename S>
struct representation_of<csr_graph_decl<InEdges>, S>
{
    using type = repr::CsrGraph<typename S::vertex_type, typename S::edge_value_type, typename S::vertex_value_type, InEdges>;
};

}  // namespace urd::detail
