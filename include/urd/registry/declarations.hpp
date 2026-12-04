// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// Every container's declaration (urd/repr/*_fwd.hpp and the like), by kind (urd/kinds.hpp: declarations_of<Kind>,
// which a kind added outside urd specializes too), in the order of preference within the kind, the first that serves
// a request being chosen
// (urd/registry/scan.hpp): the one source of that order. The order follows docs/BENCHMARKS.md:
// an open-addressing hash table is fastest at insert, lookup and clear-and-refill at every size, so it comes first
// wherever order is not asked for; node tables and segments remain for stable_refs; where order is asked for, a tree
// serves elements inserted over time. The dense containers come after the hash tables, and only a request that
// promises dense keys reaches them at all (dense is demanded); the indexed set, after them too, only a request for
// insertion order or positions. Frozen rows are flattened first; rows are kept for reuse only where their memory must
// be.

#include "urd/registry/declarations_detail.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/graphs/graphs_fwd.hpp"
#include "urd/repr/maps/dense_map_fwd.hpp"
#include "urd/repr/maps/flat_map_fwd.hpp"
#include "urd/repr/maps/grouped_fwd.hpp"
#include "urd/repr/maps/ordered_map_fwd.hpp"
#include "urd/repr/maps/parallel_hash_map_fwd.hpp"
#include "urd/repr/maps/std_map.hpp"
#include "urd/repr/maps/unordered_flat_map_fwd.hpp"
#include "urd/repr/partitions/disjoint_sets_fwd.hpp"
#include "urd/repr/pools/pools_fwd.hpp"
#include "urd/repr/queues/queues_fwd.hpp"
#include "urd/repr/records/records_fwd.hpp"
#include "urd/repr/sequences/rows_fwd.hpp"
#include "urd/repr/sequences/segmented_fwd.hpp"
#include "urd/repr/sequences/sequence.hpp"
#include "urd/repr/slots/slots_fwd.hpp"
#include "urd/repr/values/dense_set_fwd.hpp"
#include "urd/repr/values/flat_set_fwd.hpp"
#include "urd/repr/values/indexed_fwd.hpp"
#include "urd/repr/values/parallel_hash_set_fwd.hpp"
#include "urd/repr/values/sorted_block_set_fwd.hpp"
#include "urd/repr/values/std_set.hpp"
#include "urd/repr/values/unordered_flat_set_fwd.hpp"
#include "urd/repr/wrappers/layered_fwd.hpp"
#include "urd/repr/wrappers/multi_index_fwd.hpp"
#include "urd/repr/wrappers/recycling_fwd.hpp"
#include "urd/repr/wrappers/scoped_fwd.hpp"

#include <array>

