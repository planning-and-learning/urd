// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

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
namespace detail
{

/// What a recycling map and set share: Container (a std map or set, whose nodes can be taken out and put back), the
/// nodes of its erased elements, and erasing into them.
template<typename Container>
class Recycled : protected Container
{
public:
    // What the facets reach of the std map or set, and nothing else of it (tests/rules/exposure.py, rule F7).
    using Container::begin;
    using Container::contains;
    using Container::count;
    using Container::empty;
    using Container::end;
    using Container::equal_range;
    using Container::find;
    using Container::size;
    using typename Container::const_iterator;
    using typename Container::const_reference;
    using typename Container::difference_type;
    using typename Container::iterator;
    using typename Container::key_type;
    using typename Container::reference;
    using typename Container::size_type;
    using typename Container::value_type;

    // What only some of the std maps and sets have: the ordered ones bounds, the hashed ones room, the maps at.
    template<typename Key>
    [[nodiscard]] auto lower_bound(const Key& key) const
        requires OrderedLookup<Container, Key>
    { return Container::lower_bound(key); }

    template<typename Key>
    [[nodiscard]] auto upper_bound(const Key& key) const
        requires OrderedLookup<Container, Key>
    { return Container::upper_bound(key); }

    void reserve(size_type room)
        requires Reserving<Container>
    { Container::reserve(room); }

    [[nodiscard]] const auto& at(const key_type& key) const
        requires KeyedAccess<const Container, key_type>
    { return Container::at(key); }

    auto& at(const key_type& key)
        requires KeyedAccess<Container, key_type>
    { return Container::at(key); }

    friend bool operator==(const Recycled& lhs, const Recycled& rhs) { return static_cast<const Container&>(lhs) == static_cast<const Container&>(rhs); }

    size_type erase(const key_type& key)
    {
        const auto found = Container::find(key);
        if (found == Container::end())
            return 0;
        erase(const_iterator(found));
        return 1;
    }

    /// Keeps the node, its storage held; a map's value cleared (or made anew where it has no clear).
    iterator erase(const_iterator pos)
    {
        const auto after = std::next(Container::erase(pos, pos));
        auto node = Container::extract(pos);
        reset(node);
        m_free.push_back(std::move(node));
        return after;
    }

    iterator erase(const_iterator first, const_iterator last)
    {
        while (first != last)
            first = erase(first);
        return Container::erase(first, first);
    }

    void clear()
    {
        while (!Container::empty())
            erase(Container::cbegin());
    }

protected:
    template<MapNode Node>
    static void reset(Node& node)
    {
        if constexpr (Clearable<typename Node::mapped_type>)
            node.mapped().clear();
        else
            node.mapped() = typename Node::mapped_type();
    }

    template<typename Node>
    static void reset(Node& /*a set's node: nothing to clear*/)
    {
    }

    // NOLINTNEXTLINE(cppcoreguidelines-non-private-member-variables-in-classes): the derived map and set take their nodes from it
    std::vector<typename Container::node_type> m_free;

    /// Its memory is its container's and its kept nodes' (urd::memory_of).
    template<typename Held>
    friend struct urd::memory_of;

    [[nodiscard]] const Container& container() const noexcept { return *this; }
};

}  // namespace detail
}  // namespace urd::repr

namespace urd
{
namespace detail
{

/// The kept nodes: the table of them, each node, and what its value still owns.
template<typename Free>
std::size_t kept_bytes(const Free& free)
{
    using Handle = typename Free::value_type;
    auto result = (free.capacity() * sizeof(Handle)) + (free.size() * kept_node<Handle>::bytes);
    for (const auto& node : free)
    {
        if constexpr (MapNode<Handle>)
            result += memory_usage(node.key()) + memory_usage(node.mapped());
        else
            result += memory_usage(node.value());
    }
    return result;
}

}  // namespace detail
}  // namespace urd

namespace urd::detail
{

template<typename S>
struct representation_of<recycling_hash_set_decl, S>
{
    using type = repr::RecyclingHashSet<typename S::element_type>;
};

template<typename S>
struct representation_of<recycling_tree_set_decl, S>
{
    using type = repr::RecyclingTreeSet<typename S::element_type>;
};

template<typename S>
struct representation_of<recycling_hash_map_decl, S>
{
    using type = repr::RecyclingHashMap<typename S::key_type, typename S::mapped_type>;
};

template<typename S>
struct representation_of<recycling_map_decl, S>
{
    using type = repr::RecyclingMap<typename S::key_type, typename S::mapped_type, typename S::order_type>;
};

}  // namespace urd::detail
