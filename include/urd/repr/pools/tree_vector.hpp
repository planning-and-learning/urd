// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/concepts.hpp"
#include "urd/elements/data.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/pools/pools.hpp"
#include "urd/repr/pools/pools_fwd.hpp"
#include "urd/repr/values/indexed.hpp"
#include "urd/traits.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

// Rows as balanced trees whose nodes are interned, so equal subtrees of different rows are stored once. Copied
// from yggdrasil's TreeVectorSet (containers/tree_vector_set.hpp) and changed to fit urd's pools: nodes and leaves
// are interned in IndexedSets, rows go in as any range and come back as the pool's row type.

namespace urd::testing
{
struct inspect;
}  // namespace urd::testing

namespace urd::repr
{

namespace tree
{

/// The children of a subtree covering `size` >= 2 positions each cover `chunk<Arity>(size)` positions, except that
/// the last may cover fewer: the smallest power of Arity whose Arity-fold covers `size`. Positions of a block never
/// depend on later positions, so changing a position only changes its path to the root. For Arity 2 this is
/// bit_floor(size - 1).
template<std::size_t Arity>
    requires(std::has_single_bit(Arity) && Arity >= 2)
constexpr std::uint32_t chunk(std::uint32_t size) noexcept
{
    assert(size >= 2);
    constexpr auto bits = std::countr_zero(Arity);
    const auto levels = (std::bit_width(size - 1) + bits - 1) / bits;
    return std::uint32_t { 1 } << (bits * (levels - 1));
}

/// The number of children used by a subtree covering `size` >= 2 positions, in [2, Arity].
template<std::size_t Arity>
constexpr std::uint32_t num_children(std::uint32_t size) noexcept
{
    const auto step = chunk<Arity>(size);
    return (size + step - 1) / step;
}

/// The value of child slots beyond the end of a subtree, which only occur in its last node per level. Fixed so
/// that equal rows are equal trees; never read.
inline constexpr std::uint32_t unused_child = std::numeric_limits<std::uint32_t>::max();

/// Stands in for the leaf table where leaves are stored inline in their parents' child slots.
struct NoLeaves
{
    static constexpr std::size_t size() noexcept { return 0; }

    static void clear() noexcept {}
};

}  // namespace tree

/// The handle of a row in a tree pool: its root and its length (data<TreeHandle>, a value: no Store holds it).
struct TreeHandle
{
    static constexpr std::string_view name = "TreeHandle";
    using storage = urd::interned;
};

}  // namespace urd::repr

template<>
struct urd::data<urd::repr::TreeHandle>
{
    /// By default no row's (as a key's default names nothing): the empty row is tree::empty_handle().
    std::uint32_t root = repr::tree::unused_child;
    std::uint32_t size = 0;

    data() = default;

    constexpr data(std::uint32_t root_, std::uint32_t size_) : root(root_), size(size_) {}

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"root", &data::root>, urd::field<"size", &data::size>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::Members<&data::root, &data::size> {}; }
};

namespace urd::repr
{
namespace tree
{
/// No row's handle: the default one.
[[nodiscard]] constexpr data<TreeHandle> none_handle() noexcept { return {}; }

/// The empty row's handle: {0, 0}; every other row has a size.
[[nodiscard]] constexpr data<TreeHandle> empty_handle() noexcept { return { 0, 0 }; }
}  // namespace tree

/// Whether a tree pool's handle names no row (urd::is_none for handles).
[[nodiscard]] constexpr bool is_none(const data<TreeHandle>& handle) noexcept { return handle == tree::none_handle(); }

/// A pool of sequence rows (Row: a Store of values, or a vector), each a balanced tree with Arity children per node,
/// whose leaves are the row's values and whose nodes are interned: equal subtrees are stored once, across all rows.
/// Values with the size of a child index and a unique representation are stored inline in the child slots, so they
/// need no leaf table. A row written in a few positions shares all but those positions' paths to the root. With
/// ThreadSafe, threads may insert at once, and read rows already inserted while others insert.
template<typename Row, std::size_t Arity, bool ThreadSafe>
    requires(std::has_single_bit(Arity) && Arity >= 2)
class TreeVectorSet
{
    using T = std::ranges::range_value_t<Row>;
    using Children = std::array<std::uint32_t, Arity>;
    // Unique object representations make bitwise identity agree with equality (rules out float, padding).
    static constexpr bool inline_leaves = std::has_unique_object_representations_v<T> && sizeof(T) == sizeof(std::uint32_t);
    using Leaves = std::conditional_t<inline_leaves, tree::NoLeaves, InterningTable<T, ThreadSafe>>;

public:
    using value_type = Row;
    using handle_type = data<TreeHandle>;

    using write_type = Write<T>;
    using size_type = std::size_t;

    /// The units it stores: its nodes (its rows share them, and are not counted).
    [[nodiscard]] size_type size() const { return m_nodes.size(); }

    static constexpr std::size_t arity = Arity;

    /// The handle of the row, and whether inserting it stored a node (find would have given none).
    template<std::ranges::input_range Elements>
    std::pair<handle_type, bool> insert(const Elements& elements)
    {
        // A sequence row is its elements as given: nothing to put in order first. Elements held side by side are read
        // in place; others are copied side by side first.
        if constexpr (contiguous_values<Elements>)
            return insert_values(std::span<const T>(std::ranges::data(elements), std::ranges::size(elements)));
        else
        {
            const auto values = std::vector<T>(std::ranges::begin(elements), std::ranges::end(elements));
            return insert_values(values);
        }
    }

    /// The handle insert(elements) would give, where inserting would store nothing: every node of the row is held
    /// already, as a row or as a part of a longer one (an empty or one-element row needs none). Else none.
    template<std::ranges::input_range Elements>
    [[nodiscard]] handle_type find(const Elements& elements) const
    {
        if constexpr (contiguous_values<Elements>)
            return find_values(std::span<const T>(std::ranges::data(elements), std::ranges::size(elements)));
        else
        {
            const auto values = std::vector<T>(std::ranges::begin(elements), std::ranges::end(elements));
            return find_values(values);
        }
    }

    /// The row `base` with `writes` applied, which are sorted by unique position within it. Only the paths from
    /// the written positions to the root are rebuilt.
    std::pair<handle_type, bool> insert(handle_type base, std::span<const write_type> writes)
    {
        assert(std::ranges::is_sorted(writes, {}, &write_type::position));
        assert(std::ranges::adjacent_find(writes, {}, &write_type::position) == writes.end());
        assert(writes.empty() || writes.back().position < base.size);
        if (base.size == 0)
            return { base, false };
        auto storing = Storing { this, false };
        const auto root = writes_recursive(base.root, 0, base.size, writes, storing);
        assert(root.has_value());  // storing stores every node it reaches
        return { handle_type { *root, base.size }, storing.stored };
    }

    /// The handle insert(base, writes) would give, where it would store nothing: the same paths walked, each leaf and
    /// node looked up instead of stored (the base's untouched subtrees kept as they are). Else none.
    [[nodiscard]] handle_type find(handle_type base, std::span<const write_type> writes) const
    {
        assert(std::ranges::is_sorted(writes, {}, &write_type::position));
        assert(std::ranges::adjacent_find(writes, {}, &write_type::position) == writes.end());
        assert(writes.empty() || writes.back().position < base.size);
        if (base.size == 0)
            return base;
        auto finding = Finding { this };
        const auto root = writes_recursive(base.root, 0, base.size, writes, finding);
        return root ? handle_type { *root, base.size } : tree::none_handle();
    }

    [[nodiscard]] Row get(handle_type handle) const
    {
        auto values = std::vector<T>(handle.size);
        copy(handle, values);
        return Row(values.begin(), values.end());
    }

    [[nodiscard]] size_type row_size(handle_type handle) const { return handle.size; }

    /// The row's values into `out`, which must hold row_size(handle) of them.
    void copy(handle_type handle, std::span<T> out) const
    {
        if (out.size() != handle.size)
            throw std::invalid_argument("urd::repr::TreeVectorSet::read: the output must hold the row");
        if (!out.empty())
            read_recursive(handle.root, out);
    }

private:
    // Read by tests (urd::testing::inspect), not by a Store.
    friend struct urd::testing::inspect;

    [[nodiscard]] size_type num_leaves() const { return m_leaves.size(); }

public:
    [[nodiscard]] bool empty() const { return m_leaves.size() == 0 && m_nodes.empty(); }

    void clear()
    {
        m_nodes.clear();
        m_leaves.clear();
    }

private:
    // The inserts below set `stored` where they store a leaf or a node: per call, so threads never share it.
    std::uint32_t insert_leaf(const T& value, bool& stored)
    {
        if constexpr (inline_leaves)
            return std::bit_cast<std::uint32_t>(value);
        else
            return stored_at(m_leaves, m_leaves.insert(value), stored);
    }

    std::uint32_t insert_node(const Children& children, bool& stored) { return stored_at(m_nodes, m_nodes.insert(children), stored); }

    template<typename Set>
    static std::uint32_t stored_at(const Set& set, std::pair<typename Set::const_iterator, bool> inserted, bool& stored)
    {
        stored = stored || inserted.second;
        return position_of(set, inserted.first);
    }

    [[nodiscard]] std::optional<std::uint32_t> find_leaf(const T& value) const
    {
        if constexpr (inline_leaves)
            return std::bit_cast<std::uint32_t>(value);
        else
            return narrow(urd::detail::indexed_access::position(m_leaves, value));
    }

    [[nodiscard]] static std::optional<std::uint32_t> narrow(std::optional<std::size_t> position)
    { return position ? std::optional(static_cast<std::uint32_t>(*position)) : std::nullopt; }

    /// The position of `it` in `set`, taken after the insert that gave `it` (which may have moved the elements).
    template<typename Set>
    [[nodiscard]] static std::uint32_t position_of(const Set& set, typename Set::const_iterator it)
    { return static_cast<std::uint32_t>(it - set.begin()); }

    /// Whether a row's elements are values of T held side by side (read in place by insert and find).
    template<typename Elements>
    static constexpr bool contiguous_values = std::ranges::contiguous_range<Elements> && std::ranges::sized_range<Elements>
                                              && std::same_as<std::remove_cv_t<std::ranges::range_value_t<Elements>>, T>;

    std::pair<handle_type, bool> insert_values(std::span<const T> values)
    {
        if (values.empty())
            return { tree::empty_handle(), false };
        auto stored = false;
        const auto root = insert_recursive(values, stored);
        return { handle_type { root, static_cast<std::uint32_t>(values.size()) }, stored };
    }

    [[nodiscard]] handle_type find_values(std::span<const T> values) const
    {
        if (values.empty())
            return tree::empty_handle();
        const auto root = find_recursive(values);
        return root ? handle_type { *root, static_cast<std::uint32_t>(values.size()) } : tree::none_handle();
    }

    std::uint32_t insert_recursive(std::span<const T> values, bool& stored)
    {
        assert(!values.empty());
        if (values.size() == 1)
            return insert_leaf(values.front(), stored);

        const auto size = static_cast<std::uint32_t>(values.size());
        const auto step = tree::chunk<Arity>(size);
        auto children = Children {};
        children.fill(tree::unused_child);
        for (std::uint32_t k = 0, offset = 0; offset < size; ++k, offset += step)
            children[k] = insert_recursive(values.subspan(offset, std::min(step, size - offset)), stored);
        return insert_node(children, stored);
    }

    /// insert_recursive's root for `values`, looked up instead of stored: none where a node is missing.
    [[nodiscard]] std::optional<std::uint32_t> find_recursive(std::span<const T> values) const
    {
        assert(!values.empty());
        if (values.size() == 1)
            return find_leaf(values.front());

        const auto size = static_cast<std::uint32_t>(values.size());
        const auto step = tree::chunk<Arity>(size);
        auto children = Children {};
        children.fill(tree::unused_child);
        for (std::uint32_t k = 0, offset = 0; offset < size; ++k, offset += step)
        {
            const auto child = find_recursive(values.subspan(offset, std::min(step, size - offset)));
            if (!child)
                return std::nullopt;
            children[k] = *child;
        }
        return narrow(urd::detail::indexed_access::position(m_nodes, children));
    }

    /// What writes_recursive does at a written leaf and at a node on a written path: insert(base, writes) stores them
    /// (and notes whether it stored one), find(base, writes) looks them up (none where one is missing).
    struct Storing
    {
        TreeVectorSet* set;
        bool stored;

        [[nodiscard]] std::optional<std::uint32_t> leaf(const T& value) { return set->insert_leaf(value, stored); }

        [[nodiscard]] std::optional<std::uint32_t> node(const Children& children) { return set->insert_node(children, stored); }
    };

    struct Finding
    {
        const TreeVectorSet* set;

        [[nodiscard]] std::optional<std::uint32_t> leaf(const T& value) const { return set->find_leaf(value); }

        [[nodiscard]] std::optional<std::uint32_t> node(const Children& children) const
        { return narrow(urd::detail::indexed_access::position(set->m_nodes, children)); }
    };

    /// The subtree `base_root` covering [offset, offset + size) with `writes` applied: the paths from the written
    /// positions to its root rebuilt by `step` (Storing or Finding), the other subtrees the base's. None where `step`
    /// gives none for one of them.
    template<typename Step>
    std::optional<std::uint32_t>
    writes_recursive(std::uint32_t base_root, std::uint32_t offset, std::uint32_t size, std::span<const write_type> writes, Step& step) const
    {
        assert(size > 0);
        if (writes.empty())
            return base_root;
        if (size == 1)
            return step.leaf(writes.front().value);

        auto children = urd::detail::indexed_access::element(m_nodes, base_root);
        const auto step_size = tree::chunk<Arity>(size);
        for (std::uint32_t k = 0, child_offset = offset; child_offset < offset + size; ++k, child_offset += step_size)
        {
            const auto child_size = std::min(step_size, offset + size - child_offset);
            const auto split = std::ranges::lower_bound(writes, std::size_t { child_offset } + child_size, {}, &write_type::position) - writes.begin();
            const auto child = writes_recursive(children[k], child_offset, child_size, writes.first(static_cast<std::size_t>(split)), step);
            if (!child)
                return std::nullopt;
            children[k] = *child;
            writes = writes.subspan(static_cast<std::size_t>(split));
        }
        return step.node(children);
    }

    void read_recursive(std::uint32_t root, std::span<T> values) const
    {
        assert(!values.empty());
        if (values.size() == 1)
        {
            if constexpr (inline_leaves)
                values.front() = std::bit_cast<T>(root);
            else
                values.front() = urd::detail::indexed_access::element(m_leaves, root);
            return;
        }

        const auto& node = urd::detail::indexed_access::element(m_nodes, root);
        const auto size = static_cast<std::uint32_t>(values.size());
        const auto step = tree::chunk<Arity>(size);
        for (std::uint32_t k = 0, offset = 0; offset < size; ++k, offset += step)
            read_recursive(node[k], values.subspan(offset, std::min(step, size - offset)));
    }

    [[no_unique_address]] Leaves m_leaves;
    InterningTable<Children, ThreadSafe> m_nodes;

public:
    /// The members it owns memory through (urd::memory_of).
    static constexpr auto memory_members() noexcept { return Members<&TreeVectorSet::m_leaves, &TreeVectorSet::m_nodes> {}; }
};

}  // namespace urd::repr

namespace urd
{

template<>
struct include<"urd/repr/pools/tree_vector.hpp">
{
};

}  // namespace urd

namespace urd::detail
{

template<bool ThreadSafe, typename S>
struct representation_of<tree_pool_decl<false, ThreadSafe>, S>
{
    static_assert(std::same_as<typename S::handle_type, urd::index<typename S::element_type>>,
                  "urd::Store: a tree pool hands out its own handles (a root and a size), not the index urd::pool<V, H> names");
    using type = repr::TreeVectorSet<typename S::element_type, 4, ThreadSafe>;
};

}  // namespace urd::detail
