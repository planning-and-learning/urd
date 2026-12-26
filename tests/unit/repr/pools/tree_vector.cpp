// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "urd/repr/pools/tree.hpp"
#include "urd/repr/values/dense_set.hpp"
#include "urd/testing/inspect.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <limits>
#include <random>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace urd::repr::tests
{
namespace
{

struct CustomLeaf
{
    std::uint32_t first;
    std::uint32_t second;

    friend bool operator==(const CustomLeaf&, const CustomLeaf&) = default;

    using identifying_members = urd::Members<&CustomLeaf::first, &CustomLeaf::second>;
};

TEST(CommonTreeVectorSetTest, RoundTripsAndSharesTrees)
{
    {
        auto singleton_set = TreeVectorSet<std::vector<std::uint32_t>, 2> {};
        constexpr auto singleton = std::array<std::uint32_t, 1> { 7 };
        const auto singleton_index = singleton_set.insert(singleton).first;
        auto singleton_output = std::array<std::uint32_t, 1> {};
        singleton_set.copy(singleton_index, singleton_output);
        EXPECT_EQ(singleton_output, singleton);
        EXPECT_EQ(singleton_index.root, singleton.front());
        EXPECT_EQ(urd::testing::inspect::num_leaves(singleton_set), 0);
        EXPECT_EQ(urd::testing::inspect::num_nodes(singleton_set), 0);
    }

    auto set = TreeVectorSet<std::vector<std::uint32_t>, 2> {};

    const auto empty = set.insert(std::span<const std::uint32_t> {}).first;
    EXPECT_EQ(empty, urd::repr::tree::empty_handle());
    EXPECT_TRUE(set.empty());
    set.copy(empty, std::span<std::uint32_t> {});

    constexpr auto repeated = std::array<std::uint32_t, 4> { 1, 2, 1, 2 };
    const auto repeated_index = set.insert(repeated).first;
    EXPECT_EQ(repeated_index.size, repeated.size());
    EXPECT_EQ(urd::testing::inspect::num_leaves(set), 0);
    EXPECT_EQ(urd::testing::inspect::num_nodes(set), 2);

    auto output = std::array<std::uint32_t, repeated.size()> {};
    set.copy(repeated_index, output);
    EXPECT_EQ(output, repeated);

    constexpr auto shared_subtree = std::array<std::uint32_t, 2> { 1, 2 };
    const auto shared_subtree_index = set.insert(shared_subtree).first;
    auto shared_subtree_output = std::array<std::uint32_t, shared_subtree.size()> {};
    set.copy(shared_subtree_index, shared_subtree_output);
    EXPECT_EQ(shared_subtree_output, shared_subtree);
    EXPECT_EQ(urd::testing::inspect::num_leaves(set), 0);
    EXPECT_EQ(urd::testing::inspect::num_nodes(set), 2);

    EXPECT_EQ(set.insert(repeated).first, repeated_index);
    EXPECT_EQ(set.insert(shared_subtree).first, shared_subtree_index);
    EXPECT_THROW(set.copy(repeated_index, std::span<std::uint32_t>(output).first(3)), std::invalid_argument);

    set.clear();
    EXPECT_TRUE(set.empty());
    EXPECT_EQ(urd::testing::inspect::num_leaves(set), 0);
    EXPECT_EQ(urd::testing::inspect::num_nodes(set), 0);
}

TEST(CommonTreeVectorSetTest, SupportsDifferentLeafTypesAndLengths)
{
    auto float_set = TreeVectorSet<std::vector<double>, 2> {};
    constexpr auto floats = std::array<double, 5> { 1.5, 2.5, 3.5, 4.5, 5.5 };
    const auto float_index = float_set.insert(floats).first;
    auto float_output = std::array<double, floats.size()> {};
    float_set.copy(float_index, float_output);
    EXPECT_EQ(float_output, floats);
    EXPECT_EQ(urd::testing::inspect::num_leaves(float_set), floats.size());

    auto custom_set = TreeVectorSet<std::vector<CustomLeaf>, 2> {};
    constexpr auto custom = std::array<CustomLeaf, 3> { CustomLeaf { 1, 2 }, CustomLeaf { 3, 4 }, CustomLeaf { 5, 6 } };
    const auto custom_index = custom_set.insert(custom).first;
    auto custom_output = std::array<CustomLeaf, custom.size()> {};
    custom_set.copy(custom_index, custom_output);
    EXPECT_EQ(custom_output, custom);
    EXPECT_EQ(urd::testing::inspect::num_leaves(custom_set), custom.size());
}

TEST(CommonTreeVectorSetTest, StoresUintLeavesInline)
{
    auto set = TreeVectorSet<std::vector<std::uint32_t>, 2> {};

    // Values coinciding with node indices and the full value range must round-trip.
    constexpr auto max = std::numeric_limits<std::uint32_t>::max();
    constexpr auto vectors = std::array {
        std::array<std::uint32_t, 5> { 0, 1, 0, 1, 2 },
        std::array<std::uint32_t, 5> { 0, max, 0, max, 0 },
        std::array<std::uint32_t, 5> { 1, 0, 2, 1, 0 },
    };
    auto indices = std::array<urd::data<TreeHandle>, vectors.size()> {};
    for (std::size_t i = 0; i < vectors.size(); ++i)
    {
        indices[i] = set.insert(vectors[i]).first;
        auto output = std::array<std::uint32_t, 5> {};
        set.copy(indices[i], output);
        EXPECT_EQ(output, vectors[i]);
    }
    for (std::size_t i = 0; i < vectors.size(); ++i)
    {
        EXPECT_EQ(set.insert(vectors[i]).first, indices[i]);
        for (std::size_t j = i + 1; j < vectors.size(); ++j)
            EXPECT_NE(indices[i], indices[j]);
    }

    for (const auto value : { std::uint32_t { 0 }, std::uint32_t { 1 }, max })
    {
        const auto single = std::array<std::uint32_t, 1> { value };
        const auto index = set.insert(single).first;
        EXPECT_EQ(index, (urd::data<TreeHandle> { value, 1 }));
        auto output = std::array<std::uint32_t, 1> {};
        set.copy(index, output);
        EXPECT_EQ(output, single);
    }

    EXPECT_EQ(urd::testing::inspect::num_leaves(set), 0);
}

TEST(CommonTreeVectorSetTest, WritesMatchFullInsert)
{
    const auto expect_writes = [](auto set, auto values, auto writes)
    {
        using Value = typename decltype(values)::value_type;
        const auto base = set.insert(values).first;
        const auto nodes_before = urd::testing::inspect::num_nodes(set);
        const auto written = set.insert(base, std::span(writes)).first;
        for (const auto& write : writes)
            values[write.position] = write.value;
        auto output = std::vector<Value>(values.size());
        set.copy(written, output);
        EXPECT_EQ(output, values);
        EXPECT_EQ(written, set.insert(values).first);
        EXPECT_LE(urd::testing::inspect::num_nodes(set) - nodes_before, writes.size() * static_cast<std::size_t>(std::bit_width(values.size())));
    };

    // Inline leaves, a value equal to its position's old value, and the last position.
    expect_writes(TreeVectorSet<std::vector<std::uint32_t>, 2> {},
                  std::vector<std::uint32_t> { 1, 2, 3, 4, 5, 6, 7 },
                  std::vector<urd::Write<std::uint32_t>> { { 0, 9 }, { 3, 4 }, { 6, 0 } });
    // Leaf table leaves.
    expect_writes(TreeVectorSet<std::vector<double>, 2> {},
                  std::vector<double> { 1.5, 2.5, 3.5, 4.5, 5.5 },
                  std::vector<urd::Write<double>> { { 1, -2.0 }, { 4, 8.25 } });
    // No writes and single-value vectors.
    expect_writes(TreeVectorSet<std::vector<std::uint32_t>, 2> {}, std::vector<std::uint32_t> { 1, 2, 3 }, std::vector<urd::Write<std::uint32_t>> {});
    expect_writes(TreeVectorSet<std::vector<double>, 2> {}, std::vector<double> { 1.0 }, std::vector<urd::Write<double>> { { 0, 3.0 } });
}

/// Round trips, canonical trees and write deltas for vectors whose sizes leave unused child slots on the right edge.
template<typename Value, std::size_t Arity>
void expect_arity_vectors()
{
    SCOPED_TRACE(::testing::Message() << "Arity " << Arity << ", " << sizeof(Value) << "-byte values");
    auto rng = std::mt19937_64 { Arity };
    auto set = TreeVectorSet<std::vector<Value>, Arity> {};
    static_assert(decltype(set)::arity == Arity);

    auto sizes = std::vector<std::uint32_t> { 1, 2 };
    // Up to three full levels, two of the widest nodes: a third would take millions of values.
    constexpr auto largest = Arity <= 16 ? Arity * Arity * Arity : Arity * Arity;
    for (std::uint32_t power = Arity; power <= largest; power *= Arity)
        for (const auto size : { power - 1, power, power + 1 })
            sizes.push_back(size);

    for (const auto size : sizes)
    {
        // Few distinct values, so that subtrees are shared.
        auto values = std::vector<Value>(size);
        for (auto& value : values)
            value = Value(rng() % 4);

        const auto index = set.insert(values).first;
        auto output = std::vector<Value>(size);
        set.copy(index, output);
        EXPECT_EQ(output, values);
        EXPECT_EQ(set.insert(values).first, index);

        auto writes = std::vector<urd::Write<Value>> {};
        for (std::uint32_t position = 0; position < size; ++position)
            if (rng() % 5 == 0)
                writes.push_back(urd::Write<Value> { position, Value(rng() % 7) });
        const auto nodes_before = urd::testing::inspect::num_nodes(set);
        const auto written = set.insert(index, std::span<const urd::Write<Value>>(writes)).first;
        for (const auto& write : writes)
            values[write.position] = write.value;
        set.copy(written, output);
        EXPECT_EQ(output, values);
        EXPECT_EQ(written, set.insert(values).first);
        const auto bits = static_cast<std::size_t>(std::countr_zero(Arity));
        const auto levels = (static_cast<std::size_t>(std::bit_width(size)) + bits - 1) / bits + 1;
        EXPECT_LE(urd::testing::inspect::num_nodes(set) - nodes_before, writes.size() * levels);
    }
}

TEST(CommonTreeVectorSetTest, FindByWritesLooksUpTheWrittenPathsOnly)
{
    auto set = TreeVectorSet<std::vector<double>, 2> {};
    const auto base = set.insert(std::vector<double> { 1.5, 2.5, 3.5, 4.5, 5.5 }).first;
    const auto writes = std::vector<urd::Write<double>> { { 1, -2.0 }, { 4, 8.25 } };
    const auto nodes = urd::testing::inspect::num_nodes(set);
    const auto leaves = urd::testing::inspect::num_leaves(set);

    // Not stored yet: not found, and the lookup stores nothing.
    EXPECT_TRUE(is_none(set.find(base, std::span(writes))));
    EXPECT_EQ(urd::testing::inspect::num_nodes(set), nodes);
    EXPECT_EQ(urd::testing::inspect::num_leaves(set), leaves);

    const auto written = set.insert(base, std::span(writes)).first;
    EXPECT_EQ(set.find(base, std::span(writes)), written);
    EXPECT_EQ(set.find(written, std::span<const urd::Write<double>> {}), written);
    // The same row stored whole is found by its writes too.
    const auto rewritten = set.insert(std::vector<double> { 1.5, 2.5, 3.5, 4.5, 0.5 }).first;
    const auto last = std::vector<urd::Write<double>> { { 4, 0.5 } };
    EXPECT_EQ(set.find(base, std::span(last)), rewritten);
}

TEST(CommonTreeVectorSetTest, SupportsArities)
{
    expect_arity_vectors<std::uint32_t, 2>();
    expect_arity_vectors<std::uint32_t, 4>();
    expect_arity_vectors<std::uint32_t, 8>();
    expect_arity_vectors<std::uint32_t, 16>();
    expect_arity_vectors<std::uint32_t, 256>();
    expect_arity_vectors<double, 4>();  // Leaf table leaves.
    expect_arity_vectors<double, 8>();
}

/// A row's blocks, `size` of them, each zero with probability `zeros` out of 8.
std::vector<std::uint32_t> random_blocks(std::mt19937_64& rng, std::size_t size, std::uint64_t zeros)
{
    auto blocks = std::vector<std::uint32_t>(size);
    for (auto& block : blocks)
        block = rng() % 8 < zeros ? 0 : static_cast<std::uint32_t>(rng() % 3 == 0 ? std::numeric_limits<std::uint32_t>::max() : 1 + rng() % 3);
    return blocks;
}

/// The writes that make `to` of `from` resized to its length.
std::vector<urd::Write<std::uint32_t>> writes_between(const std::vector<std::uint32_t>& from, const std::vector<std::uint32_t>& to)
{
    auto writes = std::vector<urd::Write<std::uint32_t>> {};
    for (std::uint32_t position = 0; position < to.size(); ++position)
        if (to[position] != (position < from.size() ? from[position] : 0))
            writes.push_back({ position, to[position] });
    return writes;
}

template<std::size_t Arity>
void expect_zero_subtrees()
{
    SCOPED_TRACE(::testing::Message() << "Arity " << Arity);
    using Row = std::vector<std::uint32_t>;
    auto rng = std::mt19937_64 { 7 * Arity };
    auto set = TreeVectorSet<Row, Arity, false, true> {};
    auto plain = TreeVectorSet<Row, Arity> {};
    auto rows = std::vector<Row> { {} };
    auto handles = std::vector<urd::data<TreeHandle>> { set.insert(rows.front()).first };

    for (int step = 0; step < 1500; ++step)
    {
        const auto from = rng() % rows.size();
        auto row = Row {};
        if (step % 3 == 0)
            row = random_blocks(rng, rng() % 90, rng() % 9);
        else
        {
            // A few blocks of a former row changed, at its length or another, shorter or longer.
            row = rows[from];
            if (step % 3 == 1)
                row.resize(rng() % 90);
            for (auto changes = rng() % 4; changes > 0 && !row.empty(); --changes)
                row[rng() % row.size()] = static_cast<std::uint32_t>(rng() % 2);
        }
        plain.insert(row);

        // By its changes: looked up first, which stores nothing, then stored, and the same as inserted whole.
        const auto writes = writes_between(rows[from], row);
        const auto nodes = set.size();
        const auto found = set.find(handles[from], std::span(writes), row.size());
        EXPECT_EQ(set.find(row), found);
        EXPECT_EQ(set.size(), nodes);
        const auto [handle, stored] = set.insert(handles[from], std::span(writes), row.size());
        EXPECT_EQ(stored, is_none(found));
        EXPECT_EQ(stored, set.size() > nodes);
        if (!stored)
        {
            EXPECT_EQ(handle, found);
        }
        EXPECT_EQ(set.insert(row), std::pair(handle, false));
        EXPECT_EQ(set.find(handles[from], std::span(writes), row.size()), handle);
        auto flips = std::vector<urd::block_flip> {};
        for (const auto& [position, value] : writes)
            flips.push_back({ static_cast<std::uint32_t>(position), value ^ (position < rows[from].size() ? rows[from][position] : 0) });
        EXPECT_EQ(set.find_flips(handles[from], flips, row.size()), handle);
        EXPECT_EQ(set.insert_flips(handles[from], flips, row.size()), std::pair(handle, false));
        if (row.size() == rows[from].size())
        {
            EXPECT_EQ(set.insert(handles[from], std::span(writes)), std::pair(handle, false));
            EXPECT_EQ(set.find(handles[from], std::span(writes)), handle);
        }

        rows.push_back(row);
        handles.push_back(handle);
    }

    // Every row reads back, whatever the output held before, and handles are equal exactly where rows are.
    for (std::size_t each = 0; each < rows.size(); ++each)
    {
        auto output = Row(rows[each].size(), 77);
        set.copy(handles[each], output);
        EXPECT_EQ(output, rows[each]);
        const auto other = rng() % rows.size();
        EXPECT_EQ(rows[each] == rows[other], handles[each] == handles[other]);
    }
    EXPECT_LT(set.size(), plain.size());
}

TEST(CommonTreeVectorSetTest, ZeroSubtreesMatchFullInsertAtAnyLength)
{
    expect_zero_subtrees<2>();
    expect_zero_subtrees<4>();
    expect_zero_subtrees<8>();
    expect_zero_subtrees<16>();
    expect_zero_subtrees<256>();
}

TEST(CommonTreeVectorSetTest, ZeroSubtreesTakeNothing)
{
    auto set = TreeVectorSet<std::vector<std::uint32_t>, 4, false, true> {};
    const auto zeros = set.insert(std::vector<std::uint32_t>(1000)).first;
    EXPECT_TRUE(set.empty());
    EXPECT_FALSE(is_none(zeros));
    EXPECT_NE(zeros, set.insert(std::vector<std::uint32_t>(999)).first);

    // One nonzero value: a node per level, and none for the zeros beside them.
    auto row = std::vector<std::uint32_t>(1000);
    row[500] = 1;
    set.insert(row);
    EXPECT_EQ(set.size(), 5U);
    // Extended by zeros, the old root becomes a child of the new one.
    const auto extended = set.insert(set.insert(row).first, {}, 2000).first;
    EXPECT_EQ(set.size(), 6U);
    row.resize(2000);
    EXPECT_EQ(set.find(row), extended);
}

// As the blocks of a bitset, cut after the last nonzero one, rows are the trees TreeBitsetSet makes of them.
TEST(CommonTreeVectorSetTest, ZeroSubtreesHoldBitsetsAsTreeBitsetSetDoes)
{
    auto rng = std::mt19937_64 { 3 };
    auto values = TreeVectorSet<std::vector<std::uint32_t>, 4, false, true> {};
    auto bits = TreeBitsetSet<DenseSet<std::uint32_t>, 4> {};
    auto row = std::vector<std::uint32_t> {};
    auto value_handle = values.insert(row).first;
    auto bits_handle = bits.insert_blocks(row).first;
    for (int step = 0; step < 3000; ++step)
    {
        auto next = step % 50 == 0 ? random_blocks(rng, rng() % 200, 6) : row;
        next.resize(std::max<std::size_t>(next.size(), rng() % 20 == 0 ? rng() % 200 : 1));
        for (auto changes = 1 + rng() % 3; changes > 0; --changes)
            next[rng() % next.size()] = static_cast<std::uint32_t>(rng() % 3);
        while (!next.empty() && next.back() == 0)
            next.pop_back();

        auto flips = std::vector<urd::block_flip> {};
        for (std::uint32_t position = 0; position < std::max(row.size(), next.size()); ++position)
            if (const auto mask = (position < row.size() ? row[position] : 0) ^ (position < next.size() ? next[position] : 0); mask != 0)
                flips.push_back({ position, mask });
        const auto writes = writes_between(row, next);

        const auto by_values = values.insert(value_handle, std::span(writes), next.size());
        const auto by_bits = bits.insert_flips(bits_handle, flips);
        EXPECT_EQ(by_values, by_bits);
        EXPECT_EQ(values.size(), bits.size());
        auto output = std::vector<std::uint32_t>(next.size());
        values.copy(by_values.first, output);
        EXPECT_EQ(output, next);
        row = std::move(next);
        value_handle = by_values.first;
        bits_handle = by_bits.first;
    }
}

}  // namespace
}  // namespace urd::repr::tests
