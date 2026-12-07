// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// The machinery behind urd/repr/values/dense_set.hpp, which the jagged rows share; only urd's own headers include it.
// Which positions of a container were written since its last reset, so that a reset takes time in proportion to them:
// what the dense set (its words) and the jagged rows (their rows) track on request.

#include "urd/config.hpp"
#include "urd/elements/hash.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/key_range.hpp"
#include "urd/memory.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/containers/bit.hpp"
#include "urd/repr/containers/bitset_span.hpp"
#include "urd/repr/values/dense_set_fwd.hpp"
#include "urd/repr/values/sparse_set.hpp"
#include "urd/traits.hpp"

#include <algorithm>
#include <atomic>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <mutex>
#include <optional>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace urd::repr::detail
{

/// Nothing is tracked: a reset goes over every position.
struct Untracked
{
    static void insert(std::size_t /*position*/) noexcept {}

    static void erase(std::size_t /*position*/) noexcept {}

    static void clear() noexcept {}

    /// Calls reset(first, last) for the positions to reset among the `count` there are: all of them, at once.
    template<typename Reset>
    static void reset(std::size_t count, Reset reset)
    { reset(std::size_t { 0 }, count); }
};

/// The positions written are kept in a sparse set, and a reset visits only those.
struct Touched
{
    void insert(std::size_t position) { positions.insert(position); }

    void erase(std::size_t position) { positions.erase(position); }

    void clear() { positions.clear(); }

    /// Calls reset(position, position + 1) for each position written, and forgets them.
    template<typename Reset>
    void reset(std::size_t /*count*/, Reset reset)
    {
        for (const auto position : positions)
            reset(position, position + 1);
        positions.clear();
    }

    SparseSet<std::size_t> positions;
};

template<bool Track>
using Tracking = std::conditional_t<Track, Touched, Untracked>;

}  // namespace urd::repr::detail

template<>
struct urd::memory_of<urd::repr::detail::Untracked>
{
    static std::size_t bytes(const urd::repr::detail::Untracked& /*held*/) noexcept { return 0; }
};

template<>
struct urd::memory_of<urd::repr::detail::Touched>
{
    static std::size_t bytes(const urd::repr::detail::Touched& held) { return urd::memory_usage(held.positions); }
};

namespace urd::detail
{
struct dense_words;
}  // namespace urd::detail

namespace urd::detail
{

/// What urd's own operations on sets of vertices (urd/graphs.hpp) reach of a dense set, and nothing else does: its
/// keys combined with a bitset given as words (`bits` bits, bit j for key `first` + j), a word at a time. The members
/// are the set's own, private; this accessor is the one way to them, so that no public interface hands out bits.
struct dense_words
{
    template<typename K, bool T>
    static void assign(repr::DenseSet<K, T>& set, std::span<const word_t> given, std::size_t first, std::size_t bits)
    { set.assign(given, first, bits); }

    template<typename K, bool T>
    static void unite(repr::DenseSet<K, T>& set, std::span<const word_t> given, std::size_t first, std::size_t bits)
    { set.unite(given, first, bits); }

    template<typename K, bool T>
    static void intersect(repr::DenseSet<K, T>& set, std::span<const word_t> given, std::size_t first, std::size_t bits)
    { set.intersect(given, first, bits); }

    template<typename K, bool T>
    static void assign_common(repr::DenseSet<K, T>& set, const repr::DenseSet<K, T>& from, std::span<const word_t> given, std::size_t first, std::size_t bits)
    { set.assign_common(from, given, first, bits); }

    template<typename K, bool T>
    static void assign_intersection(repr::DenseSet<K, T>& set, const repr::DenseSet<K, T>& lhs, const repr::DenseSet<K, T>& rhs)
    { set.assign_intersection(lhs, rhs); }

    template<typename K, bool T>
    static void intersect_within(repr::DenseSet<K, T>& set, std::span<const word_t> given, std::size_t first, std::size_t bits)
    { set.intersect_within(given, first, bits); }

    template<typename K, bool T>
    static void subtract(repr::DenseSet<K, T>& set, std::span<const word_t> given, std::size_t first, std::size_t bits)
    { set.subtract(given, first, bits); }

    template<typename K, bool T>
    [[nodiscard]] static std::size_t count_common(const repr::DenseSet<K, T>& set, std::span<const word_t> given, std::size_t first, std::size_t bits)
    { return set.count_common(given, first, bits); }

    template<typename K, bool T, typename F>
    static void for_each_common(const repr::DenseSet<K, T>& set, std::span<const word_t> given, std::size_t first, std::size_t bits, F f)
    { set.for_each_common(given, first, bits, std::move(f)); }
};

}  // namespace urd::detail

namespace urd::detail
{

template<typename S>
struct representation_of<dense_set_decl, S>
{
    using type = repr::DenseSet<typename S::element_type>;
};

template<typename S>
struct representation_of<tracked_dense_set_decl, S>
{
    using type = repr::DenseSet<typename S::element_type, true>;
};

}  // namespace urd::detail
