// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// The memory of Boost's sorted vectors (boost::container::flat_*), which urd resolves to (urd/memory.hpp, memory_of).
// Declared on Boost's forward declarations, so this header costs no Boost container's compile.

#include "urd/repr/core/boost_memory_detail.hpp"
#include "urd/memory.hpp"

#include <boost/container/container_fwd.hpp>
#include <cstddef>

namespace urd
{

template<typename K, typename V, typename C, typename A>
struct memory_of<boost::container::flat_map<K, V, C, A>>
{
    static std::size_t bytes(const boost::container::flat_map<K, V, C, A>& held) { return detail::flat_bytes(held); }
};

template<typename K, typename V, typename C, typename A>
struct memory_of<boost::container::flat_multimap<K, V, C, A>>
{
    static std::size_t bytes(const boost::container::flat_multimap<K, V, C, A>& held) { return detail::flat_bytes(held); }
};

template<typename T, typename C, typename A>
struct memory_of<boost::container::flat_set<T, C, A>>
{
    static std::size_t bytes(const boost::container::flat_set<T, C, A>& held) { return detail::flat_bytes(held); }
};

template<typename T, typename C, typename A>
struct memory_of<boost::container::flat_multiset<T, C, A>>
{
    static std::size_t bytes(const boost::container::flat_multiset<T, C, A>& held) { return detail::flat_bytes(held); }
};
}  // namespace urd
