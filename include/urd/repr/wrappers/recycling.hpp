// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/repr/wrappers/recycling_detail.hpp"
#include "urd/repr/wrappers/recycling_fwd.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/core/std_memory.hpp"
#include "urd/repr/maps/std_map.hpp"
#include "urd/repr/values/std_set.hpp"
#include "urd/traits.hpp"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace urd::repr
{

/// A map that keeps erased values for reuse: Map (a std::map or std::unordered_map), and the nodes of erased keys,
/// their values cleared but holding their storage. A new key takes such a node, value and all, before allocating
/// one: values emptied and refilled under changing keys allocate nothing once warm.
template<typename Map>
class Recycling : public detail::Recycled<Map>
{
    using Base = detail::Recycled<Map>;
    using K = typename Map::key_type;
    using V = typename Map::mapped_type;

public:
    using typename Base::const_iterator;
    using typename Base::iterator;
    using mapped_type = V;

    Recycling() = default;

    template<std::input_iterator InputIt>
    Recycling(InputIt first, InputIt last)
    { insert(first, last); }

    /// A value built from `args` for `key` unless it has one; a kept node first, where there is one. The key is moved in
    /// from an rvalue, where it is new.
    template<typename... Args>
    std::pair<iterator, bool> try_emplace(const K& key, Args&&... args)
    { return emplaced(key, std::forward<Args>(args)...); }

    template<typename... Args>
    std::pair<iterator, bool> try_emplace(K&& key, Args&&... args)
    { return emplaced(std::move(key), std::forward<Args>(args)...); }

    template<typename M>
    std::pair<iterator, bool> insert_or_assign(const K& key, M&& mapped)
    {
        const auto [at, inserted] = try_emplace(key);
        at->second = std::forward<M>(mapped);
        return { at, inserted };
    }

    template<typename M>
    std::pair<iterator, bool> insert_or_assign(K&& key, M&& mapped)
    {
        const auto [at, inserted] = try_emplace(std::move(key));
        at->second = std::forward<M>(mapped);
        return { at, inserted };
    }

    V& operator[](const K& key) { return try_emplace(key).first->second; }

    /// A key and its value, as any pair (std::pair<const K, V>, or what iterating another map gives).
    template<typename Pair>
        requires KeyValuePair<Pair, K, V>
    std::pair<iterator, bool> insert(const Pair& pair)
    { return try_emplace(K(pair.first), pair.second); }

    template<typename Pair>
    iterator insert(const_iterator /*hint*/, const Pair& pair)
    { return insert(pair).first; }

    template<std::input_iterator InputIt>
    void insert(InputIt first, InputIt last)
    {
        std::for_each(first, last, [this](const auto& pair) { this->insert(pair); });
    }

    template<typename... Args>
    std::pair<iterator, bool> emplace(Args&&... args)
    { return insert(std::pair<K, V>(std::forward<Args>(args)...)); }

private:
    friend struct urd::memory_of<Recycling>;

    template<typename Key, typename... Args>
    std::pair<iterator, bool> emplaced(Key&& key, Args&&... args)
    {
        if (const auto found = Base::find(key); found != Base::end())
            return { found, false };
        if (m_free.empty())
            return Base::try_emplace(std::forward<Key>(key), std::forward<Args>(args)...);
        auto node = std::move(m_free.back());
        m_free.pop_back();
        node.key() = std::forward<Key>(key);
        if constexpr (sizeof...(Args) > 0)
            node.mapped() = V(std::forward<Args>(args)...);
        return { Base::insert(std::move(node)).position, true };
    }

    using Base::m_free;
};

/// A set that keeps erased nodes for reuse: Set (a std::set or std::unordered_set), and the nodes of erased elements,
/// holding their storage. A new element takes such a node before allocating one, so a set emptied and refilled
/// allocates nothing once warm, and references to its elements hold as the set's do.
template<typename Set>
class RecyclingSet : public detail::Recycled<Set>
{
    using Base = detail::Recycled<Set>;
    using T = typename Set::value_type;

public:
    using typename Base::const_iterator;
    using typename Base::iterator;

    RecyclingSet() = default;

    template<std::input_iterator InputIt>
    RecyclingSet(InputIt first, InputIt last)
    { insert(first, last); }

    std::pair<iterator, bool> insert(const T& element) { return put(element); }

    std::pair<iterator, bool> insert(T&& element) { return put(std::move(element)); }

    iterator insert(const_iterator /*hint*/, const T& element) { return insert(element).first; }

    template<std::input_iterator InputIt>
    void insert(InputIt first, InputIt last)
    {
        std::for_each(first, last, [this](const auto& element) { this->insert(T(element)); });
    }

    template<typename... Args>
    std::pair<iterator, bool> emplace(Args&&... args)
    { return insert(T(std::forward<Args>(args)...)); }

private:
    /// Inserts a kept node holding `element` where there is one, else a new one.
    template<typename U>
    std::pair<iterator, bool> put(U&& element)
    {
        if (const auto found = Base::find(element); found != Base::end())
            return { found, false };
        if (m_free.empty())
            return Base::insert(std::forward<U>(element));
        auto node = std::move(m_free.back());
        m_free.pop_back();
        node.value() = std::forward<U>(element);
        return { Base::insert(std::move(node)).position, true };
    }

    friend struct urd::memory_of<RecyclingSet>;

    using Base::m_free;
};

}  // namespace urd::repr

namespace urd
{

/// Its map's, and the nodes it keeps.
template<typename Map>
struct memory_of<repr::Recycling<Map>>
{
    static std::size_t bytes(const repr::Recycling<Map>& held) { return memory_usage(held.container()) + detail::kept_bytes(held.m_free); }
};

/// Its set's, and the nodes it keeps.
template<typename Set>
struct memory_of<repr::RecyclingSet<Set>>
{
    static std::size_t bytes(const repr::RecyclingSet<Set>& held) { return memory_usage(held.container()) + detail::kept_bytes(held.m_free); }
};

template<>
struct include<"urd/repr/wrappers/recycling.hpp">
{
};

}  // namespace urd

