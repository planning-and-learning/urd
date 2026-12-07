// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/memory.hpp"

#include <algorithm>
#include <cstddef>
#include <deque>
#include <map>
#include <memory>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace urd::detail
{

/// The bytes of a node holding a V after a header of `header` bytes.
template<typename V>
constexpr std::size_t node_bytes(std::size_t header)
{
    constexpr auto align = std::max(alignof(V), alignof(void*));
    const auto value_at = (header + alignof(V) - 1) / alignof(V) * alignof(V);
    return (value_at + sizeof(V) + align - 1) / align * align;
}

/// A red-black tree's nodes: color and parent, left and right pointers, then the value.
template<typename Tree>
std::size_t tree_bytes(const Tree& held)
{ return (held.size() * node_bytes<typename Tree::value_type>(4 * sizeof(void*))) + held_bytes(held); }

/// A hash table's nodes (a next pointer, the value, and the hash where cached) and its buckets (one pointer each; a
/// single bucket is held inside the table).
template<typename Table>
std::size_t hash_table_bytes(const Table& held)
{
    using V = typename Table::value_type;
#if defined(__GLIBCXX__)
    constexpr bool cached = std::__cache_default<typename Table::key_type, typename Table::hasher>::value;
#else
    constexpr bool cached = true;  // ponytail: libstdc++'s layout; another library's is checked by the benchmarks
#endif
    const auto node = node_bytes<V>(sizeof(void*)) + (cached ? sizeof(std::size_t) : 0);
    const auto buckets = held.bucket_count() > 1 ? held.bucket_count() * sizeof(void*) : 0;
    return (held.size() * node) + buckets + held_bytes(held);
}

/// The bytes of the node a node handle holds: the library's node type, as its node allocator allocates it.
template<typename Handle>
struct kept_node;
#if defined(__GLIBCXX__)
template<typename K, typename V, typename NodeAllocator>
struct kept_node<std::_Node_handle<K, V, NodeAllocator>>
{
    static constexpr std::size_t bytes = sizeof(typename std::allocator_traits<NodeAllocator>::value_type);
};
#endif

}  // namespace urd::detail
