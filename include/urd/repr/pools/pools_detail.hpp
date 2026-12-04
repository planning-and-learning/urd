// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/repr/pools/pools_fwd.hpp"
#include "urd/access.hpp"
#include "urd/config.hpp"
#include "urd/elements/index.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/memory.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/containers/bit.hpp"
#include "urd/repr/containers/bitset_span.hpp"
#include "urd/repr/values/indexed.hpp"
#include "urd/traits.hpp"
#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace urd::repr
{
namespace detail
{

/// How a pool keeps a row of Row. As the elements the Row holds, in its order (element_rows), or, for a set of dense
/// indices, as the words of its bits, the trailing zero words dropped, so that equal sets are equal words (word_rows).
/// Each gives the stored form of given elements (canonical), a stored row with elements put in and taken out (changed),
/// what a stored row is handed out as (view), and its elements (size, contains, read).
template<typename Row>
struct element_rows
{
    using element = std::ranges::range_value_t<Row>;
    using stored_row = std::vector<element>;

    /// The elements as the Row keeps them (a set's in order, each once).
    template<std::ranges::input_range Elements>
    [[nodiscard]] static stored_row canonical(const Elements& elements)
    {
        const auto row = Row(std::ranges::begin(elements), std::ranges::end(elements));
        return stored_row(row.begin(), row.end());
    }

    /// A stored row as its elements: a row of column widths read as them, column by column; any other as it is.
    template<bool ThreadSafe>
    [[nodiscard]] static auto elements(const SchemaRow<ThreadSafe>& row)
    { return row.template as<element>(); }

    template<typename Stored>
    [[nodiscard]] static auto elements(const Stored& row)
    { return std::ranges::subrange(std::ranges::begin(row), std::ranges::end(row)); }

    /// What a stored row is handed out as: a vector's elements as a span, any other (a span, decoding rows) as it is.
    [[nodiscard]] static std::span<const element> view(const stored_row& row) noexcept { return row; }

    template<typename Stored>
    [[nodiscard]] static Stored view(const Stored& row)
    { return row; }

    template<typename Stored>
    [[nodiscard]] static stored_row copy(const Stored& row)
    {
        const auto held = elements(row);
        return stored_row(held.begin(), held.end());
    }

    template<typename Stored>
    [[nodiscard]] static stored_row changed(const Stored& row, std::span<const element> added, std::span<const element> removed)
    {
        auto held = copy(row);
        held.insert(held.end(), added.begin(), added.end());
        std::erase_if(held, [&removed](const element& each) { return std::ranges::find(removed, each) != removed.end(); });
        return canonical(held);
    }

    template<typename Stored>
    [[nodiscard]] static std::size_t size(const Stored& row)
    { return std::ranges::size(row); }

    template<typename Stored>
    [[nodiscard]] static bool contains(const Stored& row, const element& value)
    { return std::ranges::find(elements(row), value) != std::ranges::end(elements(row)); }

    template<typename Stored>
    static void read(const Stored& row, std::span<element> out)
    { std::ranges::copy(elements(row), out.begin()); }

    /// A stored row as the Row it was given as, built from its elements where they lie.
    template<typename Stored>
    [[nodiscard]] static Row row(const Stored& stored)
    {
        const auto all = elements(stored);
        return Row(all.begin(), all.end());
    }
};

/// Whether a row gives its significant words (significant_words()): a dense set.
template<typename Row>
concept WordRow = requires(const Row& row) { row.significant_words(); };

template<typename Row>
struct word_rows
{
    using element = std::ranges::range_value_t<Row>;
    using stored_row = std::vector<word_t>;
    using bits_view = BitsetSpan<const word_t>;

    template<std::ranges::input_range Elements>
    [[nodiscard]] static stored_row canonical(const Elements& elements)
    {
        auto bits = stored_row();
        for (const auto& each : Row(std::ranges::begin(elements), std::ranges::end(elements)))
            set(bits, index_of<element>::to_index(each));
        return bits;
    }

    /// A row given as a dense set: its words as they are, a word at a time, not a key at a time.
    [[nodiscard]] static stored_row canonical(const Row& row)
        requires WordRow<Row>
    {
        const auto words = row.significant_words();
        return stored_row(words.begin(), words.end());
    }

    [[nodiscard]] static bits_view view(const stored_row& row) noexcept { return bits_view(row.data(), row.size() * bits_view::Digits); }

    [[nodiscard]] static stored_row changed(stored_row bits, std::span<const element> added, std::span<const element> removed)
    {
        for (const auto& each : added)
            set(bits, index_of<element>::to_index(each));
        for (const auto& each : removed)
            if (const auto at = index_of<element>::to_index(each); at / bits_view::Digits < bits.size())
                bit::bit_reference<word_t>(bits, at) = false;
        while (!bits.empty() && bits.back() == 0)
            bits.pop_back();
        return bits;
    }

    [[nodiscard]] static std::size_t size(const stored_row& row) noexcept { return view(row).count(); }

    [[nodiscard]] static bool contains(const stored_row& row, const element& value)
    {
        const auto at = index_of<element>::to_index(value);
        return at < view(row).size() && view(row).test(at);
    }

    static void read(const stored_row& row, std::span<element> out)
    {
        const auto bits = view(row);
        auto next = out.begin();
        for (auto at = bits.find_first(); at != bits_view::npos; at = bits.find_next(at))
            *next++ = index_of<element>::from_index(at);
    }

    /// A stored row as the Row it was given as: its set bits read out first.
    [[nodiscard]] static Row row(const stored_row& stored)
    {
        auto all = std::vector<element>(size(stored));
        read(stored, all);
        return Row(all.begin(), all.end());
    }

private:
    /// Sets bit `at`, growing the words to hold it.
    static void set(stored_row& bits, std::size_t at)
    {
        if (at / bits_view::Digits >= bits.size())
            bits.resize((at / bits_view::Digits) + 1, 0);
        bit::bit_reference<word_t>(bits, at) = true;
    }
};

/// A Store of a sequence: a row that keeps its elements as they are given.
template<typename Row>
concept sequence_store = is_store<Row> && std::same_as<typename traits_t<Row>::kind, sequence_kind>;

}  // namespace detail
}  // namespace urd::repr

namespace urd::detail
{

template<typename S>
struct representation_of<row_interner_decl, S>
{
    using type = repr::RowInterner<typename S::element_type, false, urd::width::word, typename S::handle_type>;
};

template<typename S>
struct representation_of<thread_safe_row_interner_decl, S>
{
    using type = repr::RowInterner<typename S::element_type, true, urd::width::word, typename S::handle_type>;
};

template<typename S, bool ThreadSafe>
struct representation_of<bit_row_interner_decl<ThreadSafe>, S>
{
    using type = repr::RowInterner<typename S::element_type, ThreadSafe, urd::width::bit, typename S::handle_type>;
};

template<typename S, bool ThreadSafe>
struct representation_of<schema_row_interner_decl<ThreadSafe>, S>
{
    using type = repr::RowInterner<typename S::element_type, ThreadSafe, urd::width::by_column_widths, typename S::handle_type>;
};

}  // namespace urd::detail
