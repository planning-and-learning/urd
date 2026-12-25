// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstddef>
#include <variant>

namespace urd
{

/// A Store: a data structure described by its kind and properties (urd/store.hpp).
template<typename Kind, typename... Tags>
class Store;

template<typename... Ks>
struct key;

// The kinds, defined in urd/kinds.hpp. Their defaults are here, on their first declarations, so that a declarations header
// can name a Store without its definition.
template<typename K>
struct set;
template<typename K, typename V>
struct map;
template<typename V>
struct multiset;
template<typename V, typename P = std::size_t>
struct sequence;
template<typename V>
struct queue;
template<typename V, typename H = key<V>>
struct pool;
template<typename V>
struct slots;
template<typename K>
struct partition;
template<typename V, typename E = std::monostate, typename D = std::monostate>
struct graph;

// A Store by the name of its kind: Set<int, sorted> is Store<set<int>, sorted>, the same class, so that a function template
// deduces from either. A request that also names a kind's further types (the positions of a sequence, the handle of a
// pool, the data of a graph) is written with Store: they cannot be told from properties.

template<typename K, typename... Tags>
using Set = Store<set<K>, Tags...>;

template<typename K, typename V, typename... Tags>
using Map = Store<map<K, V>, Tags...>;

template<typename V, typename... Tags>
using Multiset = Store<multiset<V>, Tags...>;

template<typename V, typename... Tags>
using Sequence = Store<sequence<V>, Tags...>;

template<typename V, typename... Tags>
using Queue = Store<queue<V>, Tags...>;

template<typename V, typename... Tags>
using Pool = Store<pool<V>, Tags...>;

template<typename V, typename... Tags>
using Slots = Store<slots<V>, Tags...>;

template<typename K, typename... Tags>
using Partition = Store<partition<K>, Tags...>;

template<typename V, typename... Tags>
using Graph = Store<graph<V>, Tags...>;

/// Whether T is a Store. Known from its name alone, so that what a Store is as an element or a row (its facts, held_as)
/// is read from its request and never by completing it: a Store's container is defined only where the Store is held,
/// not where it is named as another Store's element.
template<typename T>
inline constexpr bool is_store = false;

}  // namespace urd
