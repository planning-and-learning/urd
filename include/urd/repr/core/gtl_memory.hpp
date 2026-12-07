// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// The memory of gtl's hash tables (urd/memory.hpp, memory_of): the single tables urd's unordered sets and maps are, and
// the sharded ones its parallel sets and maps are, counted by gtl itself, so their layout is gtl's.

#include "urd/memory.hpp"
#include "urd/repr/core/gtl_memory_detail.hpp"

#include <cstddef>
#include <gtl/phmap.hpp>
#include <type_traits>

namespace urd
{

/// The sharded sets: what urd's parallel sets are, and the table of a thread-safe indexed set.
template<typename T, typename H, typename E, typename A, std::size_t N, typename M, typename C>
struct memory_of<gtl::parallel_flat_hash_set<T, H, E, A, N, M, C>>
{
    static std::size_t bytes(const gtl::parallel_flat_hash_set<T, H, E, A, N, M, C>& held) { return detail::sharded_table_bytes(held); }
};

/// gtl's single table: its buffer as gtl counts it, and what the elements own.
template<typename T, typename H, typename E, typename A>
struct memory_of<gtl::flat_hash_set<T, H, E, A>>
{
    static std::size_t bytes(const gtl::flat_hash_set<T, H, E, A>& held) { return detail::single_table_bytes(held); }
};

template<typename K, typename V, typename H, typename E, typename A>
struct memory_of<gtl::flat_hash_map<K, V, H, E, A>>
{
    static std::size_t bytes(const gtl::flat_hash_map<K, V, H, E, A>& held) { return detail::single_table_bytes(held); }
};

template<typename T, typename H, typename E, typename A, std::size_t N, typename M, typename C>
struct memory_of<gtl::parallel_node_hash_set<T, H, E, A, N, M, C>>
{
    static std::size_t bytes(const gtl::parallel_node_hash_set<T, H, E, A, N, M, C>& held) { return detail::sharded_table_bytes(held); }
};

}  // namespace urd
