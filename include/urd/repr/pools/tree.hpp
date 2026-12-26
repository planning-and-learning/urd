// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/config.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/data.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/containers/bit.hpp"
#include "urd/repr/containers/bitset_span.hpp"
#include "urd/repr/pools/pools.hpp"
#include "urd/repr/pools/pools_fwd.hpp"
#include "urd/repr/pools/tree_detail.hpp"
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

// Rows as balanced trees whose nodes are interned, so equal subtrees of different rows are stored once. One tree
// (tree::Trees) holds rows of values; the pools over it differ in what a row is: TreeVectorSet's are sequences, their
// values the leaves; TreeBitsetSet's are sets of indices, the 32-bit blocks of their bits the leaves. Copied from
// yggdrasil's TreeVectorSet and TreeBitsetSet and changed to fit urd's pools: nodes and leaves are interned in
// IndexedSets, rows go in as any range and come back as the pool's row type.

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

    using fields = urd::Fields<urd::field<"root", &data::root>, urd::field<"size", &data::size>>;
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

using BlockFlip = urd::block_flip;

namespace tree
{

/// Rows of values of T, each a balanced tree with Arity children per node, whose leaves are the row's values and whose
/// nodes are interned: equal subtrees are stored once, across all rows. Values with the size of a child index and a
/// unique representation are stored inline in the child slots, so they need no leaf table. A row changed in a few
/// positions shares all but those positions' paths to the root. With ThreadSafe, threads may insert at once, and read
/// rows already inserted while others insert. With ZeroSubtrees (inline values), a subtree of zeros only is a reserved
/// child value instead of a node: it takes nothing, reads skip it, and a row may change its length.
///
/// A row goes in as `Values`: a span of T, or what reads as one (size, empty, front, subspan).
template<typename T, std::size_t Arity, bool ThreadSafe, bool ZeroSubtrees>
class Trees
{
    using Children = std::array<std::uint32_t, Arity>;
    // Unique object representations make bitwise identity agree with equality (rules out float, padding).
    static constexpr bool inline_leaves = std::has_unique_object_representations_v<T> && sizeof(T) == sizeof(std::uint32_t);
    static_assert(!ZeroSubtrees || inline_leaves, "urd::zero_subtrees: a row's values are 32 bits wide, without padding, equal where their bits are");
    using Leaves = std::conditional_t<inline_leaves, NoLeaves, InterningTable<T, ThreadSafe>>;
    using Nodes = InterningTable<Children, ThreadSafe>;

public:
    using handle_type = data<TreeHandle>;

    /// With ZeroSubtrees, the root of an all-zero subtree of more than one value. A zero value is its bits, 0. It never
    /// meets a node's index, nor a value: which of them a child slot holds follows from the size it covers.
    static constexpr std::uint32_t zero_subtree = std::numeric_limits<std::uint32_t>::max();

    [[nodiscard]] std::size_t num_nodes() const { return m_nodes.size(); }

    [[nodiscard]] std::size_t num_leaves() const { return m_leaves.size(); }

    void clear()
    {
        m_nodes.clear();
        m_leaves.clear();
    }

    /// The handle of the row, and whether inserting it stored a leaf or a node.
    template<typename Values>
    std::pair<handle_type, bool> insert(const Values& values)
    {
        auto storing = Storing { this, false };
        return { whole(values, storing), storing.stored };
    }

    /// The handle insert(values) would give, where inserting would store nothing; else none.
    template<typename Values>
    [[nodiscard]] handle_type find(const Values& values) const
    {
        auto finding = Finding { this };
        return whole(values, finding);
    }

    /// The row `base` cut or, with zeros, extended to `size` values (another length than its own needs ZeroSubtrees), and
    /// then with `changes` applied: Write<T> or BlockFlip, sorted by unique position below `size`. Only the paths from
    /// the changed positions to the root, and those along a changed end, are rebuilt; the base's other subtrees are kept.
    template<typename Change>
    std::pair<handle_type, bool> insert(handle_type base, std::span<const Change> changes, std::size_t size)
    {
        auto storing = Storing { this, false };
        return { changed(base, changes, size, storing), storing.stored };
    }

    /// The handle insert(base, changes, size) would give, where it would store nothing: the same paths walked, each leaf
    /// and node looked up instead of stored. Else none.
    template<typename Change>
    [[nodiscard]] handle_type find(handle_type base, std::span<const Change> changes, std::size_t size) const
    {
        auto finding = Finding { this };
        return changed(base, changes, size, finding);
    }

    /// The row's values into `out`, which must hold as many as the handle counts.
    void read(handle_type handle, std::span<T> out) const
    {
        if (out.size() != handle.size)
            throw std::invalid_argument("urd::repr: a tree pool's row is read into as many values as it holds");
        if (!out.empty())
            read_recursive(handle.root, out);
    }

    /// The value at `position` of the row (0 past its end), read along one path.
    [[nodiscard]] T at(handle_type handle, std::uint32_t position) const
        requires ZeroSubtrees
    {
        if (position >= handle.size)
            return std::bit_cast<T>(std::uint32_t { 0 });
        return std::bit_cast<T>(*subtree(handle, position, 1));
    }

    /// Calls f(position, value) for each nonzero value of the row, in order, along the tree; allocates nothing.
    template<typename F>
    void for_each_nonzero(handle_type handle, F f) const
        requires ZeroSubtrees
    {
        if (handle.size > 0)
            nonzero_recursive(handle.root, 0, handle.size, f);
    }

private:
    /// What the walks below do at a leaf and at a node: insert stores them (and notes whether it stored one: per call, so
    /// threads never share it), find looks them up (none where one is missing).
    struct Storing
    {
        Trees* trees;
        bool stored;

        [[nodiscard]] std::optional<std::uint32_t> leaf(const T& value) { return position_of(trees->m_leaves, trees->m_leaves.insert(value)); }

        [[nodiscard]] std::optional<std::uint32_t> node(const Children& children) { return position_of(trees->m_nodes, trees->m_nodes.insert(children)); }

    private:
        /// The position an insert gave, taken after it (it may have moved the elements).
        template<typename Set>
        std::uint32_t position_of(const Set& set, std::pair<typename Set::const_iterator, bool> inserted)
        {
            stored = stored || inserted.second;
            return static_cast<std::uint32_t>(inserted.first - set.begin());
        }
    };

    struct Finding
    {
        const Trees* trees;

        [[nodiscard]] std::optional<std::uint32_t> leaf(const T& value) const { return narrow(urd::detail::indexed_access::position(trees->m_leaves, value)); }

        [[nodiscard]] std::optional<std::uint32_t> node(const Children& children) const
        { return narrow(urd::detail::indexed_access::position(trees->m_nodes, children)); }

    private:
        [[nodiscard]] static std::optional<std::uint32_t> narrow(std::optional<std::size_t> position)
        { return position ? std::optional(static_cast<std::uint32_t>(*position)) : std::nullopt; }
    };

    /// The root of a value: its bits where it is stored inline, else what `step` (Storing or Finding) gives its leaf.
    template<typename Step>
    static std::optional<std::uint32_t> leaf(const T& value, Step& step)
    {
        if constexpr (inline_leaves)
            return std::bit_cast<std::uint32_t>(value);
        else
            return step.leaf(value);
    }

    /// The root of a subtree covering `size` values with these children: zero_subtree where they are all zero, else what
    /// `step` gives their node.
    template<typename Step>
    static std::optional<std::uint32_t> node(const Children& children, std::uint32_t size, Step& step)
    {
        if (all_zero(children, size))
            return zero_subtree;
        return step.node(children);
    }

    /// The root of `size` zeros (ZeroSubtrees).
    static constexpr std::uint32_t zero(std::uint32_t size) { return size == 1 ? 0 : zero_subtree; }

    /// The number of values the k-th child of a subtree covering `size` values covers.
    static constexpr std::uint32_t child_size(std::uint32_t size, std::uint32_t k)
    { return std::min(chunk<Arity>(size), size - k * chunk<Arity>(size)); }

    static constexpr bool all_zero(const Children& children, std::uint32_t size)
    {
        if constexpr (ZeroSubtrees)
        {
            for (std::uint32_t k = 0; k < num_children<Arity>(size); ++k)
                if (children[k] != zero(child_size(size, k)))
                    return false;
            return true;
        }
        else
            return false;
    }

    static constexpr Children unused_children()
    {
        auto children = Children {};
        children.fill(unused_child);
        return children;
    }

    /// The children of the subtree `root` covering `size` > 1 values.
    [[nodiscard]] Children children_of(std::uint32_t root, std::uint32_t size) const
    {
        if constexpr (ZeroSubtrees)
            if (root == zero_subtree)
            {
                auto children = unused_children();
                for (std::uint32_t k = 0; k < num_children<Arity>(size); ++k)
                    children[k] = zero(child_size(size, k));
                return children;
            }
        return urd::detail::indexed_access::element(m_nodes, root);
    }

    [[nodiscard]] static handle_type handle_of(std::optional<std::uint32_t> root, std::size_t size)
    { return root ? handle_type { *root, static_cast<std::uint32_t>(size) } : none_handle(); }

    template<typename Values, typename Step>
    static handle_type whole(const Values& values, Step& step)
    { return values.empty() ? empty_handle() : handle_of(whole_recursive(values, step), values.size()); }

    template<typename Values, typename Step>
    static std::optional<std::uint32_t> whole_recursive(const Values& values, Step& step)
    {
        assert(!values.empty());
        if (values.size() == 1)
            return leaf(values.front(), step);

        const auto size = static_cast<std::uint32_t>(values.size());
        auto children = unused_children();
        for (std::uint32_t k = 0, offset = 0; offset < size; ++k, offset += chunk<Arity>(size))
        {
            const auto child = whole_recursive(values.subspan(offset, child_size(size, k)), step);
            if (!child)
                return std::nullopt;
            children[k] = *child;
        }
        return node(children, size, step);
    }

    template<typename Change, typename Step>
    [[nodiscard]] handle_type changed(handle_type base, std::span<const Change> changes, std::size_t size, Step& step) const
    {
        assert(std::ranges::is_sorted(changes, {}, &Change::position));
        assert(std::ranges::adjacent_find(changes, {}, &Change::position) == changes.end());
        assert(changes.empty() || changes.back().position < size);
        if (size == 0)
            return empty_handle();
        if constexpr (ZeroSubtrees)
            return handle_of(resized_recursive(base, 0, static_cast<std::uint32_t>(size), changes, step), size);
        else
        {
            assert(size == base.size);
            return handle_of(changed_recursive(base.root, 0, base.size, changes, step), size);
        }
    }

    /// The children of [offset, offset + size), each given by `child(root, its offset, its size, its changes)` from its
    /// root in `children`, as one subtree: none where `child` or `step` gives none.
    template<typename Change, typename Step, typename Child>
    static std::optional<std::uint32_t>
    rebuilt(Children children, std::uint32_t offset, std::uint32_t size, std::span<const Change> changes, Step& step, Child child)
    {
        for (std::uint32_t k = 0, child_offset = offset; k < num_children<Arity>(size); ++k, child_offset += chunk<Arity>(size))
        {
            const auto covered = child_size(size, k);
            const auto split = std::ranges::lower_bound(changes, child_offset + covered, {}, &Change::position) - changes.begin();
            const auto root = child(children[k], child_offset, covered, changes.first(static_cast<std::size_t>(split)));
            if (!root)
                return std::nullopt;
            children[k] = *root;
            changes = changes.subspan(static_cast<std::size_t>(split));
        }
        return node(children, size, step);
    }

    /// The subtree `root` covering [offset, offset + size) with `changes` applied.
    template<typename Change, typename Step>
    std::optional<std::uint32_t>
    changed_recursive(std::uint32_t root, std::uint32_t offset, std::uint32_t size, std::span<const Change> changes, Step& step) const
    {
        assert(size > 0);
        if (changes.empty())
            return root;
        if (size == 1)
        {
            if constexpr (std::same_as<Change, BlockFlip>)
            {
                static_assert(inline_leaves, "a flip changes the bits of a value stored inline");
                return root ^ changes.front().mask;
            }
            else
                return leaf(changes.front().value, step);
        }
        return rebuilt(children_of(root, size),
                       offset,
                       size,
                       changes,
                       step,
                       [&](std::uint32_t child, std::uint32_t child_offset, std::uint32_t covered, std::span<const Change> its)
                       { return changed_recursive(child, child_offset, covered, its, step); });
    }

    /// The subtree covering [offset, offset + size) of the base's row resized and changed. Where the base has a subtree
    /// for just these positions, changed_recursive goes on from it; else its children are looked for: at most one per
    /// level, the one across the shorter row's end, or on the way down to the smaller row's root.
    template<typename Change, typename Step>
    std::optional<std::uint32_t>
    resized_recursive(handle_type base, std::uint32_t offset, std::uint32_t size, std::span<const Change> changes, Step& step) const
    {
        if (const auto root = subtree(base, offset, size))
            return changed_recursive(*root, offset, size, changes, step);
        return rebuilt(unused_children(),
                       offset,
                       size,
                       changes,
                       step,
                       [&](std::uint32_t /*child*/, std::uint32_t child_offset, std::uint32_t covered, std::span<const Change> its)
                       { return resized_recursive(base, child_offset, covered, its, step); });
    }

    /// The row's subtree covering exactly [offset, offset + size), read along one path; zeros past its end. None where it
    /// has none, as the range crosses its end or lies across its subtrees.
    [[nodiscard]] std::optional<std::uint32_t> subtree(handle_type row, std::uint32_t offset, std::uint32_t size) const
    {
        if (offset >= row.size)
            return zero(size);
        if (size > row.size - offset)
            return std::nullopt;
        auto root = row.root;
        auto root_size = row.size;
        while (root_size != size)
        {
            if (root == zero_subtree)
                return zero(size);
            const auto k = offset / chunk<Arity>(root_size);
            offset -= k * chunk<Arity>(root_size);
            root = urd::detail::indexed_access::element(m_nodes, root)[k];
            root_size = child_size(root_size, k);
            if (size > root_size - offset)
                return std::nullopt;
        }
        return root;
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
        if constexpr (ZeroSubtrees)
            if (root == zero_subtree)
            {
                std::ranges::fill(values, std::bit_cast<T>(std::uint32_t { 0 }));
                return;
            }
        const auto& children = urd::detail::indexed_access::element(m_nodes, root);
        const auto size = static_cast<std::uint32_t>(values.size());
        for (std::uint32_t k = 0, offset = 0; offset < size; ++k, offset += chunk<Arity>(size))
            read_recursive(children[k], values.subspan(offset, child_size(size, k)));
    }

    template<typename F>
    void nonzero_recursive(std::uint32_t root, std::uint32_t offset, std::uint32_t size, F& f) const
    {
        if (root == zero(size))
            return;
        if (size == 1)
        {
            f(offset, std::bit_cast<T>(root));
            return;
        }
        const auto& children = urd::detail::indexed_access::element(m_nodes, root);
        for (std::uint32_t k = 0, at = 0; at < size; ++k, at += chunk<Arity>(size))
            nonzero_recursive(children[k], offset + at, child_size(size, k), f);
    }

    [[no_unique_address]] Leaves m_leaves;
    Nodes m_nodes;

public:
    /// The members it owns memory through (urd::memory_of).
    static constexpr auto memory_members() noexcept { return Members<&Trees::m_leaves, &Trees::m_nodes> {}; }
};

}  // namespace tree

/// A pool of sequence rows (Row: a Store of values, or a vector), each a tree of its values (tree::Trees).
template<typename Row, std::size_t Arity, bool ThreadSafe, bool ZeroSubtrees>
    requires(std::has_single_bit(Arity) && Arity >= 2)
class TreeVectorSet
{
    using T = std::ranges::range_value_t<Row>;

public:
    using value_type = Row;
    using handle_type = data<TreeHandle>;

    using write_type = Write<T>;
    using size_type = std::size_t;

    /// The units it stores: its nodes (its rows share them, and are not counted).
    [[nodiscard]] size_type size() const { return m_trees.num_nodes(); }

    static constexpr std::size_t arity = Arity;

    /// The handle of the row, and whether inserting it stored a node (find would have given none).
    template<std::ranges::input_range Elements>
    std::pair<handle_type, bool> insert(const Elements& elements)
    {
        return with_values(elements, [this](std::span<const T> values) { return m_trees.insert(values); });
    }

    /// The handle insert(elements) would give, where inserting would store nothing: every node of the row is held
    /// already, as a row or as a part of a longer one (an empty or one-element row needs none). Else none.
    template<std::ranges::input_range Elements>
    [[nodiscard]] handle_type find(const Elements& elements) const
    {
        return with_values(elements, [this](std::span<const T> values) { return m_trees.find(values); });
    }

    /// The row `base` with `writes` applied, which are sorted by unique position within it. Only the paths from
    /// the written positions to the root are rebuilt.
    std::pair<handle_type, bool> insert(handle_type base, std::span<const write_type> writes) { return m_trees.insert(base, writes, base.size); }

    /// The handle insert(base, writes) would give, where it would store nothing: the same paths walked, each leaf and
    /// node looked up instead of stored (the base's untouched subtrees kept as they are). Else none.
    [[nodiscard]] handle_type find(handle_type base, std::span<const write_type> writes) const { return m_trees.find(base, writes, base.size); }

    /// The row `base` cut or, with zeros, extended to `size` values, and then with `writes` applied (sorted by unique
    /// position below `size`). Subtrees of the base that cover the same positions in both are kept.
    std::pair<handle_type, bool> insert(handle_type base, std::span<const write_type> writes, size_type size)
        requires ZeroSubtrees
    { return m_trees.insert(base, writes, size); }

    /// The handle insert(base, writes, size) would give, where it would store nothing. Else none.
    [[nodiscard]] handle_type find(handle_type base, std::span<const write_type> writes, size_type size) const
        requires ZeroSubtrees
    { return m_trees.find(base, writes, size); }

    /// As insert(base, writes, size), its changes flips of the values' bits: the base's values need not be known.
    std::pair<handle_type, bool> insert_flips(handle_type base, std::span<const BlockFlip> flips, size_type size)
        requires ZeroSubtrees
    { return m_trees.insert(base, flips, size); }

    /// The handle insert_flips(base, flips, size) would give, where it would store nothing. Else none.
    [[nodiscard]] handle_type find_flips(handle_type base, std::span<const BlockFlip> flips, size_type size) const
        requires ZeroSubtrees
    { return m_trees.find(base, flips, size); }

    [[nodiscard]] Row get(handle_type handle) const
    {
        auto values = std::vector<T>(handle.size);
        copy(handle, values);
        return Row(values.begin(), values.end());
    }

    [[nodiscard]] size_type row_size(handle_type handle) const { return handle.size; }

    /// The row's values into `out`, which must hold row_size(handle) of them.
    void copy(handle_type handle, std::span<T> out) const { m_trees.read(handle, out); }

private:
    // Read by tests (urd::testing::inspect), not by a Store.
    friend struct urd::testing::inspect;

    [[nodiscard]] size_type num_leaves() const { return m_trees.num_leaves(); }

public:
    [[nodiscard]] bool empty() const { return m_trees.num_leaves() == 0 && m_trees.num_nodes() == 0; }

    void clear() { m_trees.clear(); }

private:
    /// f of a row's values side by side: a sequence row is its elements as given, nothing to put in order first. Elements
    /// held side by side are read in place; others are copied side by side first.
    template<typename Elements, typename F>
    static auto with_values(const Elements& elements, F f)
    {
        if constexpr (std::ranges::contiguous_range<Elements> && std::ranges::sized_range<Elements>
                      && std::same_as<std::remove_cv_t<std::ranges::range_value_t<Elements>>, T>)
            return f(std::span<const T>(std::ranges::data(elements), std::ranges::size(elements)));
        else
        {
            const auto values = std::vector<T>(std::ranges::begin(elements), std::ranges::end(elements));
            return f(std::span<const T>(values));
        }
    }

    tree::Trees<T, Arity, ThreadSafe, ZeroSubtrees> m_trees;

public:
    /// The members it owns memory through (urd::memory_of).
    static constexpr auto memory_members() noexcept { return Members<&TreeVectorSet::m_trees> {}; }
};

/// Whether a row takes its words from a function that fills them in place (assign_words(count, fill)).
template<typename Row, typename Word>
concept FilledByWords = requires(Row& row, void (*fill)(std::span<Word>)) { row.assign_words(std::size_t {}, fill); };

/// A pool of rows that are sets of indices (Row: a dense Store of keys), each a tree of the 32-bit blocks of its
/// bits (tree::Trees, all-zero subtrees not stored). Block i always sits at position i, so changing a block only
/// changes its path to the root; a handle names the root and the number of blocks up to the last nonzero one, so equal
/// sets have equal handles.
template<typename Row, std::size_t Arity, bool ThreadSafe>
    requires(std::has_single_bit(Arity) && Arity >= 2)
class TreeBitsetSet
{
    using K = std::ranges::range_value_t<Row>;
    using Block = std::uint32_t;
    /// The blocks a word of a row's bits holds (urd/config.hpp): block i of a row is part i % blocks_per_word of word
    /// i / blocks_per_word, low parts first.
    static constexpr std::size_t blocks_per_word = word_bits / std::numeric_limits<Block>::digits;
    using Bits = BitsetSpan<Block>;
    using ConstBits = BitsetSpan<const Block>;
    /// Whether a row keeps its bits as words (urd::word_t: a dense set), which it hands out up to its last nonzero one.
    template<typename Elements>
    static constexpr bool keeps_words = requires(const Elements& row) {
        { row.significant_words() } -> std::convertible_to<std::span<const word_t>>;
    };

public:
    /// A row's blocks, and a change to one of them, as the block interface takes them.
    using block_type = Block;
    using flip_type = BlockFlip;
    using value_type = Row;
    using handle_type = data<TreeHandle>;

    using size_type = std::size_t;

    /// The units it stores: its nodes (its rows share them, and are not counted).
    [[nodiscard]] size_type size() const { return m_trees.num_nodes(); }

    static constexpr std::size_t arity = Arity;

    // The rows, as their elements.

    /// The handle of the row, and whether inserting it stored a node (find would have given none).
    template<std::ranges::input_range Elements>
    std::pair<handle_type, bool> insert(const Elements& elements)
    { return store_blocks(std::span<const Block>(blocks_of(elements))); }

    /// A row that keeps its bits (a dense set: significant_words()), by its words, read as blocks in place:
    /// allocates nothing.
    template<std::ranges::input_range Elements>
        requires keeps_words<Elements>
    std::pair<handle_type, bool> insert(const Elements& row)
    { return store_blocks(WordBlocks(row.significant_words())); }

    /// The handle insert(elements) would give, where inserting would store nothing: every node of the row is held
    /// already, as a row or as a part of a longer one (all-zero parts and one-block rows need none). Else none.
    template<std::ranges::input_range Elements>
    [[nodiscard]] handle_type find(const Elements& elements) const
    {
        const auto blocks = blocks_of(elements);
        return m_trees.find(std::span<const Block>(blocks));
    }

    template<std::ranges::input_range Elements>
        requires keeps_words<Elements>
    [[nodiscard]] handle_type find(const Elements& row) const
    { return m_trees.find(WordBlocks(row.significant_words())); }

    /// The row `base` with `added` put in and then `removed` taken out. Only the paths from the changed blocks, and
    /// from blocks at a changed length, to the root are rebuilt.
    std::pair<handle_type, bool> insert(handle_type base, std::span<const K> added, std::span<const K> removed)
    {
        // Each element once, by its index: whether it ends up in the row decides whether its bit flips.
        auto touched = std::vector<std::size_t>();
        for (const auto& element : added)
            touched.push_back(index_of<K>::to_index(element));
        for (const auto& element : removed)
            touched.push_back(index_of<K>::to_index(element));
        std::ranges::sort(touched);
        touched.erase(std::ranges::unique(touched).begin(), touched.end());
        const auto listed = [](std::span<const K> elements, std::size_t bit)
        { return std::ranges::any_of(elements, [bit](const K& each) { return index_of<K>::to_index(each) == bit; }); };
        auto flips = std::vector<BlockFlip>();
        for (const auto bit : touched)
        {
            const bool was = contains(base, index_of<K>::from_index(bit));
            const bool is = !listed(removed, bit) && (listed(added, bit) || was);
            if (is != was)
                flips.push_back({ static_cast<std::uint32_t>(Bits::block_index(bit)), Block { 1 } << Bits::block_pos(bit) });
        }
        normalize(flips);
        return insert_flips(base, flips);
    }

    /// Whether the row of `handle` holds `element`, read along one path, not by reading the row.
    [[nodiscard]] bool contains(handle_type handle, const K& element) const
    {
        if (!index_of<K>::is_index(element))
            return false;
        const auto bit = index_of<K>::to_index(element);
        const auto block = m_trees.at(handle, static_cast<std::uint32_t>(Bits::block_index(bit)));
        return ConstBits(&block, Bits::Digits).test(Bits::block_pos(bit));
    }

    [[nodiscard]] Row get(handle_type handle) const
    {
        auto elements = std::vector<K>(row_size(handle));
        copy(handle, elements);
        return Row(elements.begin(), elements.end());
    }

    /// How many elements the row holds: the set bits, read along the tree; allocates nothing.
    [[nodiscard]] size_type row_size(handle_type handle) const
    {
        auto count = size_type { 0 };
        m_trees.for_each_nonzero(handle, [&count](std::uint32_t /*position*/, Block block) { count += static_cast<size_type>(std::popcount(block)); });
        return count;
    }

    /// The row's elements, in key order, into `out`, which must hold row_size(handle) of them; allocates nothing.
    void copy(handle_type handle, std::span<K> out) const
    {
        if (out.size() != row_size(handle))
            throw std::invalid_argument("urd::repr::TreeBitsetSet::read: the output must hold the row");
        auto next = out.begin();
        m_trees.for_each_nonzero(
            handle,
            [&next](std::uint32_t position, Block block)
            { bit::for_each_set_bit(block, [&](std::size_t i) { *next++ = index_of<K>::from_index(std::size_t { position } * Bits::Digits + i); }); });
    }

    /// The row into `out`, a row that takes its bits as words (a dense set: assign_words), word by word into its
    /// storage, which is reused: allocates nothing where `out` holds as many words already.
    void copy(handle_type handle, Row& out) const
        requires FilledByWords<Row, word_t>
    {
        out.assign_words(bit::ceil_div<std::size_t>(handle.size, blocks_per_word),
                         [this, handle](std::span<word_t> words)
                         {
                             m_trees.for_each_nonzero(handle,
                                                      [&words](std::uint32_t position, Block block) {
                                                          bit::write_int<word_t>(words.subspan(position / blocks_per_word),
                                                                                 block,
                                                                                 Bits::Digits * (position % blocks_per_word),
                                                                                 Bits::Digits);
                                                      });
                         });
    }

    // The rows, as their blocks, as yggdrasil's TreeBitsetSet offers them.

    /// The handle of the row with these blocks, whose last block must not be zero, and whether inserting it stored a node.
    std::pair<handle_type, bool> insert_blocks(std::span<const Block> blocks) { return store_blocks(blocks); }

    /// The handle insert_blocks would give, where it would store nothing; else none.
    [[nodiscard]] handle_type find_blocks(std::span<const Block> blocks) const { return m_trees.find(blocks); }

    /// The row `base` with `flips` applied, sorted by unique position; trimmed to its last nonzero block.
    std::pair<handle_type, bool> insert_flips(handle_type base, std::span<const BlockFlip> flips)
    {
        const auto size = delta_size(base, flips);
        return m_trees.insert(base, kept(flips, size), size);
    }

    /// The handle insert_flips would give, where it would store nothing: the same paths walked, each node looked up
    /// instead of stored (the base's untouched subtrees kept as they are). Else none.
    [[nodiscard]] handle_type find_flips(handle_type base, std::span<const BlockFlip> flips) const
    {
        const auto size = delta_size(base, flips);
        return m_trees.find(base, kept(flips, size), size);
    }

    /// The row's blocks into `blocks`, which must hold handle.size of them.
    void read_blocks(handle_type handle, std::span<Block> blocks) const { m_trees.read(handle, blocks); }

private:
    // Read by its own inserts of flips.
    /// Sorts flips by position and combines those of one block, dropping those that cancel out.
    static void normalize(std::vector<BlockFlip>& flips)
    {
        std::ranges::sort(flips, {}, &BlockFlip::position);
        auto last = std::size_t { 0 };
        for (const auto& flip : flips)
        {
            if (last > 0 && flips[last - 1].position == flip.position)
                flips[last - 1].mask ^= flip.mask;
            else
                flips[last++] = flip;
        }
        flips.resize(last);
        std::erase_if(flips, [](const BlockFlip& flip) { return flip.mask == 0; });
    }

public:
    [[nodiscard]] bool empty() const { return m_trees.num_nodes() == 0; }

    void clear() { m_trees.clear(); }

private:
    /// Words read as the blocks they hold (blocks_per_word each, low parts first), without a copy; up to the last nonzero
    /// block: a row for tree::Trees, as a span of blocks is.
    class WordBlocks
    {
    public:
        explicit WordBlocks(std::span<const word_t> words) : m_words(words), m_count(blocks_per_word * words.size())
        {
            while (m_count > 0 && (*this)[m_count - 1] == Block { 0 })
                --m_count;
        }

        [[nodiscard]] std::size_t size() const noexcept { return m_count; }

        [[nodiscard]] bool empty() const noexcept { return m_count == 0; }

        [[nodiscard]] Block operator[](std::size_t i) const noexcept
        {
            const auto at = m_first + i;
            return static_cast<Block>(bit::read_int<word_t>(m_words.subspan(at / blocks_per_word), Bits::Digits * (at % blocks_per_word), Bits::Digits));
        }

        [[nodiscard]] Block front() const noexcept { return (*this)[0]; }

        [[nodiscard]] Block back() const noexcept { return (*this)[m_count - 1]; }

        [[nodiscard]] WordBlocks subspan(std::size_t offset, std::size_t count) const noexcept
        {
            auto part = *this;
            part.m_first += offset;
            part.m_count = count;
            return part;
        }

    private:
        std::span<const word_t> m_words;
        std::size_t m_first = 0;
        std::size_t m_count = 0;
    };

    /// The blocks of the row holding `elements`, up to its last nonzero block.
    template<std::ranges::input_range Elements>
    [[nodiscard]] static std::vector<Block> blocks_of(const Elements& elements)
    {
        auto bits = std::vector<std::size_t>();
        for (const auto& element : elements)
            bits.push_back(index_of<K>::to_index(K(element)));
        const auto width = bits.empty() ? std::size_t { 0 } : std::ranges::max(bits) + 1;
        auto blocks = std::vector<Block>(Bits::num_blocks(width));
        auto row = Bits(blocks.data(), width);
        for (const auto bit : bits)
            row.set(bit);
        return blocks;
    }

    /// A row stored by its blocks (a span, or WordBlocks), up to its last nonzero one.
    template<typename Blocks>
    std::pair<handle_type, bool> store_blocks(const Blocks& blocks)
    {
        if (!blocks.empty() && blocks.back() == Block { 0 })
            throw std::invalid_argument("urd::repr::TreeBitsetSet::insert_blocks: the last block must not be zero");
        return m_trees.insert(blocks);
    }

    /// The flips within a row's first `size` blocks: those past them clear blocks the row is cut before.
    [[nodiscard]] static std::span<const BlockFlip> kept(std::span<const BlockFlip> flips, std::uint32_t size)
    { return flips.first(static_cast<std::size_t>(std::ranges::lower_bound(flips, size, {}, &BlockFlip::position) - flips.begin())); }

    /// The number of blocks of the row `base` with `flips` applied, up to its last nonzero block. A flip past the base
    /// sets a block (a normalized flip is not zero); else the base's last block, which is not zero, keeps the size,
    /// unless a flip clears it: then the blocks before it are read, from the back, along their paths.
    [[nodiscard]] std::uint32_t delta_size(handle_type base, std::span<const BlockFlip> flips) const
    {
        if (flips.empty())
            return base.size;
        if (flips.back().position >= base.size)
            return flips.back().position + 1;
        if (flips.back().position + 1 < base.size)
            return base.size;
        auto next = flips.size();
        for (auto position = base.size; position > 0; --position)
        {
            auto block = m_trees.at(base, position - 1);
            if (next > 0 && flips[next - 1].position == position - 1)
            {
                block ^= flips[next - 1].mask;
                --next;
            }
            if (block != Block { 0 })
                return position;
        }
        return 0;
    }

    tree::Trees<Block, Arity, ThreadSafe, true> m_trees;

public:
    /// The members it owns memory through (urd::memory_of).
    static constexpr auto memory_members() noexcept { return Members<&TreeBitsetSet::m_trees> {}; }
};

}  // namespace urd::repr

namespace urd
{

template<>
struct include<"urd/repr/pools/tree.hpp">
{
};

}  // namespace urd
