// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// What a Store is, checked at compile time: the order of a request's properties does not matter, what a request
// implies, the interface its properties give (in the standard's names), which Stores hash, compare and order, and
// that a Store adds no space to its representation. What each request resolves to is docs/RESOLUTION.md, checked by
// the resolution test; only what that table cannot show is here.

#include "urd/repr/maps/bidirectional_csr.hpp"
#include "urd/repr/maps/csr_multimap.hpp"
#include "urd/repr/maps/dense_multimap.hpp"
#include "urd/repr/maps/flat_map.hpp"
#include "urd/repr/maps/index_map.hpp"
#include "urd/repr/maps/ordered_map.hpp"
#include "urd/repr/maps/postings.hpp"
#include "urd/repr/maps/std_map.hpp"
#include "urd/repr/maps/unordered_flat_map.hpp"
#include "urd/repr/partitions/disjoint_sets.hpp"
#include "urd/repr/pools/pools.hpp"
#include "urd/repr/queues/queue.hpp"
#include "urd/repr/queues/ring_fifo.hpp"
#include "urd/repr/sequences/jagged.hpp"
#include "urd/repr/sequences/row_pool.hpp"
#include "urd/repr/sequences/segmented.hpp"
#include "urd/repr/sequences/sequence.hpp"
#include "urd/repr/values/dense_set.hpp"
#include "urd/repr/values/flat_set.hpp"
#include "urd/repr/values/indexed.hpp"
#include "urd/repr/values/sorted_block_set.hpp"
#include "urd/repr/values/sparse_set.hpp"
#include "urd/repr/values/std_set.hpp"
#include "urd/repr/values/unordered_flat_set.hpp"
#include "urd/repr/wrappers/layered_pool.hpp"
#include "urd/repr/wrappers/recycling.hpp"
#include "urd/store.hpp"

#include <algorithm>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <gtest/gtest.h>
#include <iterator>
#include <limits>
#include <map>
#include <numeric>
#include <random>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace
{

using urd::Map;
using urd::map;
using urd::Multiset;
using urd::multiset;
using urd::Queue;
using urd::Sequence;
using urd::Set;
using urd::set;

// The order of the properties does not matter.
static_assert(std::same_as<Set<int, urd::sorted>, Set<int, urd::sorted>>);
// The same request in any order of its tags is over the same representation; each spelling is its own class, so that
// function templates deduce through it.
static_assert(std::same_as<Multiset<int, urd::unique, urd::sorted>::representation, Multiset<int, urd::sorted, urd::unique>::representation>);

// What a request is: what it states, and what that means (urd::meaning): a set's keys are unique, a frozen Store's
// references are stable. Values without keys are a sequence by kind, not by a tag.
static_assert(urd::has<Set<int>, urd::unique>);
static_assert(std::same_as<urd::container_traits<Sequence<int>>::kind, urd::sequence_kind> && !urd::has<Sequence<int>, urd::dense>);
static_assert(urd::has<Set<int, urd::frozen>, urd::stable_refs>);
// store_of: by kind, element types and tags held, whatever else the request states and in whatever order.
static_assert(urd::store_of<Set<int, urd::sorted>, set<int>, urd::sorted>);
static_assert(urd::store_of<const Set<int, urd::sorted, urd::stable_refs>&, set<int>, urd::sorted>);
static_assert(urd::store_of<Multiset<int, urd::unique, urd::sorted>, multiset<int>, urd::sorted, urd::unique>);
static_assert(urd::store_of<Set<int, urd::frozen>, set<int>, urd::monotone>);
static_assert(urd::store_of<Set<int>, set<int>>);
static_assert(!urd::store_of<Set<int>, set<int>, urd::sorted>);
static_assert(!urd::store_of<Set<std::int64_t, urd::sorted>, set<int>, urd::sorted>);
static_assert(!urd::store_of<Sequence<int>, set<int>>);
static_assert(!urd::store_of<int, set<int>>);

// What each request resolves to (pinned, so a change in the selection shows up here). Where no order is asked
// for, an open-addressing hash table, which docs/BENCHMARKS.md finds fastest at every size.
// The registry's names: each container with urd's hash, equality and order.
// Few elements: contiguous storage first, node-based containers last, a hash table before a tree among them.
// Elements that must not move: segments, unless nothing changes anyway.
// Maps: by key, as the sets are by element.
// A multimap is postings: a key's values together, one probe away. Stable references need the node-based table.
// A map of rows holds the inner Stores; flattening by dense key comes with dense maps.
// A map's values change by key, or through its iterators as in the standard's maps (its keys stay const); a frozen map's
// do not. Only a map with unique keys has at and try_emplace.
template<typename S>
concept can_assign_by_key = requires(S store) { store[1] = 2; };
template<typename S>
concept can_try_emplace = requires(S store) { store.try_emplace(1, 2); };
static_assert(can_assign_by_key<Map<int, int>> && !can_assign_by_key<Map<int, int, urd::frozen>>);
static_assert(can_try_emplace<Map<int, int>> && !can_try_emplace<Map<int, int, urd::multi>>);
static_assert(std::same_as<decltype(*Map<int, int>().begin()), std::pair<const int, int>&>);
static_assert(std::same_as<decltype(*std::declval<const Map<int, int>&>().begin()), const std::pair<const int, int>&>);
static_assert(std::same_as<decltype(*Map<int, int, urd::frozen>().begin()), const std::pair<const int, int>&>);

// Dense keys (indices): stored by position, a bitset where nothing else is asked, a sparse set where clear must be
// O(1).
// A bitset that clears only the words it set: sorted, cleared in time proportional to its elements.
// Values that never move: the slots in segments, without the lock the thread-safe map pays.

// Insertion order and positions: an indexed set. A set that is positional keeps insertion order unless it asks to be
// sorted, so that an element's position is its index (an interner).
static_assert(urd::has<Set<int, urd::positional>, urd::insertion_ordered, urd::unique>);
static_assert(!urd::has<Set<int, urd::insertion_ordered>, urd::positional>);

// A frozen multimap by dense key: compressed sparse rows, each key's values a span.
// A dense multimap that grows: a vector of values per index (runir's graph builders).

// Scopes and layers: a scoped map is a flat hash table with an undo log; a layered map a slot per index over a
// parent.
// Scopes over the map the other properties pick: a tree with sorted, a slot per index with dense.
// Layers over the dense map the other properties pick: the thread-safe generation map with constant_clear or concurrent.

// The log over the set the other properties pick: a tracked bitset for dense keys, a tree for sorted, nodes for
// stable references (runir's denotation states, tyr's delta fact sets).

// Sets and maps shared by threads, by hashed keys: gtl's sharded tables.
// By an indexable key too: without dense, a hash table, not a slot per index.
// Stability with concurrency on hashed keys: the node tables, whose elements a rehash leaves in place.
// gtl's table keeps no storage for reuse, and a dense map may not stand in for it (its keys were not promised).
static_assert(!urd::detail::choose<urd::detail::to_spec<map<int, int>, urd::concurrent, urd::retains>::type>::found);

// An interner shared by threads: insertion order, elements that never move, inserts from threads at once.
// Elements that never move, without the lock: stability alone buys no synchronization.

// Maps in insertion order: hashed keys, or dense ones placed by index with O(1) clear; a dense set in insertion order.
static_assert(urd::has<Map<int, double, urd::dense, urd::insertion_ordered>::representation, urd::constant_clear>);

// Rows: a Store of Stores.

// Rows of bits whose number and lengths are fixed: one array of words, each row a bitset over its part.
using BitRowSets = Sequence<Set<std::size_t, urd::dense>, urd::fixed_shape>;
static_assert(std::same_as<BitRowSets::reference, urd::repr::BitsetSpan<std::uint64_t>>);
template<typename S>
concept can_change_rows = requires(S rows, typename S::value_type row) { rows.push_back(row); } || requires(S rows) { rows.clear(); };
static_assert(can_change_rows<Sequence<Set<std::size_t, urd::dense>>> && !can_change_rows<BitRowSets>);

// Storage kept for reuse, or returned: the containers that do so.

// Stores as hashed keys: those whose contents fix their order (sorted, canonical, sequences) hash by them; an
// unordered one does not, since its iteration order is not its contents' (compile-fail cases 28 and 29).
static_assert(urd::hashable<Set<int, urd::sorted, urd::frozen>> && urd::hashable<Set<int, urd::dense, urd::sorted>> && urd::hashable<Sequence<int>>
              && urd::hashable<Sequence<int, urd::frozen>>);
static_assert(!urd::hashable<Set<int>> && !urd::hashable<Set<int, urd::dense, urd::constant_clear>>);
// Compared and ordered by their request alone: any iterable Store compares equal by contents; one iterated in an
// order its request fixes (sorted, insertion_ordered, a sequence) is ordered, so it can be a sorted key.
static_assert(urd::EqualityComparableByEqualTo<Set<int>> && urd::EqualityComparableByEqualTo<Sequence<int>>);
static_assert(urd::orderable<Set<int, urd::sorted>> && urd::orderable<Sequence<int>> && urd::orderable<Set<int, urd::positional, urd::monotone>>
              && !urd::orderable<Set<int>> && !urd::orderable<Queue<int, urd::fifo>>);
using SortedKey = Set<int, urd::sorted, urd::frozen>;
using BitKey = Set<int, urd::dense, urd::frozen, urd::sorted>;

// Only what was asked for: a set that reclaims is a tree, which is sorted, but it was not asked to be sorted, so it
// is not.
static_assert(!urd::has<Set<int, urd::reclaims>, urd::sorted>);
static_assert(urd::has<Set<int, urd::sorted, urd::small>, urd::sorted>);
static_assert(urd::has<Set<int, urd::small>, urd::unique>);

// A Store adds no space to its representation: the facets it does not have are empty bases.
static_assert(sizeof(Sequence<int>) == sizeof(Sequence<int>::representation));
static_assert(sizeof(Map<int, int, urd::sorted>) == sizeof(Map<int, int, urd::sorted>::representation));

// The interface follows from the properties, in the standard's names.
template<typename S>
concept can_insert = requires(S store, int element) { store.insert(element); };
template<typename S>
concept can_push_back = requires(S store, int element) { store.push_back(element); };
template<typename S>
concept can_erase = requires(S store, int element) { store.erase(store.begin()); };
template<typename S>
concept can_search = requires(const S store, int element) { store.lower_bound(element); };
template<typename S>
concept can_assign = requires(S store, int element) { store[0] = element; };
static_assert(can_insert<Set<int>> && can_erase<Set<int>> && !can_push_back<Set<int>>);
static_assert(!can_insert<Set<int, urd::frozen>> && !can_erase<Set<int, urd::frozen>>);
static_assert(can_push_back<Sequence<int, urd::monotone>> && !can_erase<Sequence<int, urd::monotone>>);
static_assert(!can_erase<Set<int, urd::nonempty>>);
// clear() is removal too: none where nothing is removed (monotone, frozen, nonempty); monotone_until_clear removes by
// clear() alone, of every kind.
template<typename S>
concept can_clear = requires(S store) { store.clear(); };
template<typename S>
concept can_erase_value = requires(S store, int element) { store.erase(element); };
template<typename S>
concept can_erase_handle = requires(S store, typename S::handle_type handle) { store.erase(handle); };
using Row = Sequence<int, urd::frozen>;
static_assert(!can_clear<Set<int, urd::monotone>> && !can_clear<Sequence<int, urd::monotone>> && !can_clear<urd::Pool<Row, urd::monotone>>
              && !can_clear<urd::Pool<Row, urd::monotone, urd::layered>>);
static_assert(!can_clear<Set<int, urd::frozen>> && !can_clear<Sequence<int, urd::frozen>> && !can_clear<Set<int, urd::nonempty>>);
static_assert(can_clear<Set<int, urd::monotone_until_clear>> && !can_erase<Set<int, urd::monotone_until_clear>>
              && !can_erase_value<Set<int, urd::monotone_until_clear>>);
static_assert(can_clear<Sequence<int, urd::monotone_until_clear>> && !can_erase<Sequence<int, urd::monotone_until_clear>>
              && can_push_back<Sequence<int, urd::monotone_until_clear>>);
static_assert(can_clear<urd::Pool<Row, urd::monotone_until_clear, urd::layered>> && !can_erase_handle<urd::Pool<Row, urd::monotone_until_clear>>
              && can_erase_handle<urd::Pool<Row>>);
static_assert(urd::store_of<Set<int, urd::monotone>, set<int>, urd::monotone_until_clear>
              && !urd::store_of<Set<int, urd::monotone_until_clear>, set<int>, urd::monotone>);
// A sorted Store is searched by order; a sorted sequence keeps elements by value, as std::flat_multiset.
static_assert(can_search<Set<int, urd::sorted>> && !can_search<Set<int>>);
static_assert(can_insert<Multiset<int, urd::sorted>> && !can_push_back<Multiset<int, urd::sorted>>);
// Elements change in place where the kind keeps them where they are put (a sequence) and the Store is not frozen: a
// monotone one only never removes. A multiset or a set places them by value, so they stay as they are.
static_assert(can_assign<Sequence<int>> && can_assign<Sequence<int, urd::monotone>>);
static_assert(!can_assign<Multiset<int, urd::sorted>> && !can_assign<Sequence<int, urd::frozen>>);
static_assert(!can_assign<Set<int, urd::positional>>);
// A unique set's insert says whether it inserted; a multiset's does not.
static_assert(std::same_as<decltype(Set<int>().insert(1).second), bool>);
static_assert(std::same_as<decltype(Multiset<int, urd::sorted>().insert(1)), Multiset<int, urd::sorted>::iterator>);

}  // namespace
