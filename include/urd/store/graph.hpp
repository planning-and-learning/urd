// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// A graph's interface (urd::graph<V, E, D>, urd/kinds.hpp): its vertices, their data and neighbours (graph), adding
// and removing (graph_building, graph_removal), its edges by number with their data (graph_edges), and its parts
// (graph_parts). Each member forwards to one member of the container (rules
// F1, F6).

#include "urd/graph_types.hpp"
#include "urd/store/graph_detail.hpp"
#include "urd/config.hpp"
#include "urd/cost.hpp"
#include "urd/store/types.hpp"

#include <concepts>
#include <cstddef>
#include <optional>
#include <type_traits>
#include <utility>

