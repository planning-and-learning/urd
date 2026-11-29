// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "urd/repr/pools/tree_bitset.hpp"

#include "urd/repr/values/dense_set.hpp"
#include "urd/testing/inspect.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <limits>
#include <map>
#include <random>
#include <span>
#include <stdexcept>
#include <vector>

namespace urd::repr::tests
{
namespace
{

using Block = std::uint32_t;
using Row = DenseSet<std::uint32_t>;

std::vector<Block> to_blocks(const std::map<std::uint32_t, Block>& words)
{
    auto blocks = std::vector<Block>(words.empty() ? 0 : words.rbegin()->first + 1);
    for (const auto& [position, block] : words)
        blocks[position] = block;
    return blocks;
}

template<typename Set>
std::vector<Block> read_all(const Set& set, typename Set::handle_type index)
{
    auto blocks = std::vector<Block>(index.size);
    set.read_blocks(index, blocks);
    return blocks;
}

TEST(CommonTreeBitsetSetTest, RoundTripsAndSkipsZeroBlocks)
{
    auto set = TreeBitsetSet<Row, 2> {};

    const auto empty = set.insert_blocks(std::span<const Block> {}).first;
    EXPECT_EQ(empty, urd::repr::tree::empty_handle());
    EXPECT_TRUE(set.empty());
    set.read_blocks(empty, std::span<Block> {});

    constexpr auto single = std::array<Block, 1> { 0b1011 };
    const auto single_index = set.insert_blocks(single).first;
    EXPECT_EQ(single_index.size, 1);
    EXPECT_EQ(read_all(set, single_index), std::vector<Block>(single.begin(), single.end()));
    EXPECT_EQ(single_index.root, single.front());  // Blocks are stored inline.
    EXPECT_EQ(urd::testing::inspect::num_nodes(set), 0);

    // Leading zero blocks and zero subtrees are not stored.
    constexpr auto sparse = std::array<Block, 8> { 0, 0, 0, 0, 0, 0, 0, 7 };
    const auto sparse_index = set.insert_blocks(sparse).first;
    EXPECT_EQ(read_all(set, sparse_index), std::vector<Block>(sparse.begin(), sparse.end()));
    EXPECT_EQ(urd::testing::inspect::num_nodes(set), 3);

    auto far = std::vector<Block>(std::size_t { 1 } << 20);
    far.front() = 1;
    far.back() = Block { 1 } << 31;
    const auto far_index = set.insert_blocks(far).first;
    EXPECT_EQ(read_all(set, far_index), far);

    EXPECT_EQ(set.insert_blocks(single).first, single_index);
    EXPECT_EQ(set.insert_blocks(sparse).first, sparse_index);
    EXPECT_THROW(static_cast<void>(set.insert_blocks(std::array<Block, 2> { 1, 0 })), std::invalid_argument);
    EXPECT_THROW(set.read_blocks(sparse_index, std::span<Block>(far).first(3)), std::invalid_argument);

    set.clear();
    EXPECT_TRUE(set.empty());
}

TEST(CommonTreeBitsetSetTest, DistinguishesAllOnesBlocksFromZeroSubtrees)
{
    using Flip = BlockFlip;
    auto set = TreeBitsetSet<Row, 2> {};

    // An all-ones block has the bit pattern of the zero-subtree sentinel, but leaves are read by position.
    constexpr auto ones = ~Block { 0 };
    for (const auto& blocks :
         { std::vector<Block> { ones }, std::vector<Block> { ones, ones }, std::vector<Block> { 0, ones }, std::vector<Block> { ones, 0, 0, ones } })
    {
        const auto index = set.insert_blocks(blocks).first;
        EXPECT_EQ(read_all(set, index), blocks);
    }

    const auto base = set.insert_blocks(std::vector<Block> { 1, 2, 3 }).first;
    const auto flipped = set.insert_flips(base, std::array<Flip, 2> { Flip { 0, ones ^ 1 }, Flip { 2, 3 } }).first;
    EXPECT_EQ(flipped, set.insert_blocks(std::vector<Block> { ones, 2 }).first);
    EXPECT_EQ(set.insert_flips(flipped, std::array<Flip, 1> { Flip { 0, ones } }).first, set.insert_blocks(std::vector<Block> { 0, 2 }).first);
}

TEST(CommonTreeBitsetSetTest, DeltaInsertMatchesFullInsert)
{
    using Flip = BlockFlip;
    auto set = TreeBitsetSet<Row, 2> {};

    const auto base = set.insert_blocks(std::array<Block, 5> { 1, 2, 3, 4, 5 }).first;

    // Same size: only the path to block 2 is new.
    const auto nodes_before = urd::testing::inspect::num_nodes(set);
    const auto changed = set.insert_flips(base, std::array<Flip, 1> { Flip { 2, 0b11 } }).first;
    EXPECT_EQ(changed, set.insert_blocks(std::array<Block, 5> { 1, 2, 0, 4, 5 }).first);
    EXPECT_LE(urd::testing::inspect::num_nodes(set) - nodes_before, 3);

    // Growing and shrinking.
    const auto grown = set.insert_flips(base, std::array<Flip, 1> { Flip { 9, 1 } }).first;
    EXPECT_EQ(grown, set.insert_blocks(std::array<Block, 10> { 1, 2, 3, 4, 5, 0, 0, 0, 0, 1 }).first);
    const auto shrunk = set.insert_flips(grown, std::array<Flip, 2> { Flip { 4, 5 }, Flip { 9, 1 } }).first;
    EXPECT_EQ(shrunk, set.insert_blocks(std::array<Block, 4> { 1, 2, 3, 4 }).first);
    EXPECT_EQ(set.insert_flips(shrunk, std::array<Flip, 1> { Flip { 4, 5 } }).first, base);

    // No flips leaves the index unchanged; clearing everything gives the empty index.
    EXPECT_EQ(set.insert_flips(base, std::span<const Flip> {}).first, base);
    EXPECT_EQ(set.insert_flips(base, std::array<Flip, 5> { Flip { 0, 1 }, Flip { 1, 2 }, Flip { 2, 3 }, Flip { 3, 4 }, Flip { 4, 5 } }).first,
              urd::repr::tree::empty_handle());
    EXPECT_EQ(set.insert_flips(urd::repr::tree::empty_handle(), std::array<Flip, 1> { Flip { 3, 8 } }).first,
              set.insert_blocks(std::array<Block, 4> { 0, 0, 0, 8 }).first);
}

TEST(CommonTreeBitsetSetTest, DeltaFindLooksUpTheChangedPathsOnly)
{
    using Flip = BlockFlip;
    auto set = TreeBitsetSet<Row, 2> {};

    const auto base = set.insert_blocks(std::array<Block, 5> { 1, 2, 3, 4, 5 }).first;
    const auto nodes = urd::testing::inspect::num_nodes(set);

    // A changed block whose path is not stored: not found, nothing stored.
    EXPECT_TRUE(urd::repr::is_none(set.find_flips(base, std::array<Flip, 1> { Flip { 2, 0b11 } })));
    EXPECT_EQ(urd::testing::inspect::num_nodes(set), nodes);
    const auto changed = set.insert_blocks(std::array<Block, 5> { 1, 2, 0, 4, 5 }).first;
    EXPECT_EQ(set.find_flips(base, std::array<Flip, 1> { Flip { 2, 0b11 } }), changed);

    // No flips: the base; clearing every block: the empty row.
    EXPECT_EQ(set.find_flips(base, std::span<const Flip> {}), base);
    EXPECT_EQ(set.find_flips(base, std::array<Flip, 5> { Flip { 0, 1 }, Flip { 1, 2 }, Flip { 2, 3 }, Flip { 3, 4 }, Flip { 4, 5 } }),
              urd::repr::tree::empty_handle());

    // A cleared last block shortens the row: found as the shorter row stored whole, which inserting the flips does not
    // store again.
    const auto shorter = set.insert_blocks(std::array<Block, 3> { 1, 2, 3 }).first;
    const auto before = urd::testing::inspect::num_nodes(set);
    const auto clear_tail = std::array<Flip, 2> { Flip { 3, 4 }, Flip { 4, 5 } };
    EXPECT_EQ(set.find_flips(base, clear_tail), shorter);
    EXPECT_EQ(set.insert_flips(base, clear_tail), std::pair(shorter, false));
    EXPECT_EQ(urd::testing::inspect::num_nodes(set), before);
}

TEST(CommonTreeBitsetSetTest, DeltaInsertAcrossPowerOfTwoSizes)
{
    using Flip = BlockFlip;
    auto set = TreeBitsetSet<Row, 2> {};

    // Sizes just below, at, and above powers of two, where the shapes of base and result differ most.
    for (const std::uint32_t from : { 1u, 2u, 7u, 64u, 65u, 511u, 512u, 513u, 1000u })
    {
        for (const std::uint32_t to : { 1u, 3u, 63u, 64u, 65u, 257u, 512u, 513u, 1500u })
        {
            auto base_blocks = std::vector<Block>(from);
            for (std::uint32_t i = 0; i < from; ++i)
                base_blocks[i] = static_cast<Block>(i % 3 == 0 ? i + 1 : 0);
            base_blocks.back() = 1;
            const auto base = set.insert_blocks(base_blocks).first;

            // Set the new last block, clear the old last block if it lies beyond, and change one block in between.
            auto blocks = base_blocks;
            blocks.resize(std::max(from, to), Block { 0 });
            auto flips = std::vector<Flip> {};
            const auto middle = std::min(from, to) / 2;
            flips.push_back(Flip { middle, Block { 0b100 } });
            if (to - 1 != middle && blocks[to - 1] == 0)
                flips.push_back(Flip { to - 1, Block { 1 } });
            for (std::uint32_t i = to; i < from; ++i)
                if (blocks[i] != 0)
                    flips.push_back(Flip { i, blocks[i] });
            std::ranges::sort(flips, {}, &Flip::position);
            for (const auto& flip : flips)
                blocks[flip.position] ^= flip.mask;
            while (!blocks.empty() && blocks.back() == 0)
                blocks.pop_back();

            EXPECT_EQ(set.insert_flips(base, flips).first, set.insert_blocks(blocks).first) << "from " << from << " to " << to;
        }
    }
}

TEST(CommonTreeBitsetSetTest, RandomDeltaChainsMatchFullInsert)
{
    using Flip = BlockFlip;

    auto rng = std::mt19937_64 { 42 };
    auto set = TreeBitsetSet<Row, 2> {};
    auto reference = TreeBitsetSet<Row, 2> {};

    for (const std::uint32_t universe : { 1u, 3u, 64u, 200u, 5000u })
    {
        for (std::size_t chain = 0; chain < 20; ++chain)
        {
            auto words = std::map<std::uint32_t, Block> {};
            auto index = urd::repr::tree::empty_handle();
            auto position = std::uniform_int_distribution<std::uint32_t>(0, universe - 1);
            auto num_flips = std::uniform_int_distribution<std::size_t>(0, 6);

            for (std::size_t step = 0; step < 50; ++step)
            {
                auto flips = std::map<std::uint32_t, Block> {};
                for (std::size_t k = num_flips(rng); k > 0; --k)
                    flips[position(rng)] ^= Block { 1 } << (rng() % 32);

                auto flip_list = std::vector<Flip> {};
                for (const auto& [p, mask] : flips)
                {
                    if (mask == 0)
                        continue;
                    flip_list.push_back(Flip { p, mask });
                    words[p] ^= mask;
                    if (words[p] == 0)
                        words.erase(p);
                }

                const auto blocks = to_blocks(words);
                const auto nodes_before = urd::testing::inspect::num_nodes(set);
                const auto height = blocks.empty() ? std::size_t { 0 } : static_cast<std::size_t>(std::bit_width(blocks.size()));
                // A lookup by the same flips stores nothing, and finds the row exactly where inserting stores nothing.
                const auto found = set.find_flips(index, flip_list);
                EXPECT_EQ(urd::testing::inspect::num_nodes(set), nodes_before);
                const auto [inserted, stored] = set.insert_flips(index, flip_list);
                EXPECT_EQ(urd::repr::is_none(found), stored);
                if (!urd::repr::is_none(found))
                {
                    EXPECT_EQ(found, inserted);
                }
                EXPECT_EQ(set.find_flips(index, flip_list), inserted);
                index = inserted;

                // Changing a block and growing or shrinking each rebuild at most one path.
                EXPECT_LE(urd::testing::inspect::num_nodes(set) - nodes_before, (flip_list.size() + 2) * (height + 1));
                EXPECT_EQ(read_all(set, index), blocks);
                EXPECT_EQ(index, set.insert_blocks(blocks).first);
                EXPECT_EQ(read_all(reference, reference.insert_blocks(blocks).first), blocks);
            }
        }
    }
}

/// Sizes 1, Arity +- 1, Arity^2 +- 1 and Arity^3 +- 1 have unused child slots on the right edge.
template<std::size_t Arity>
std::vector<std::uint32_t> arity_sizes()
{
    auto sizes = std::vector<std::uint32_t> { 1, 2 };
    for (std::uint32_t power = Arity; power <= Arity * Arity * Arity; power *= Arity)
        for (const auto size : { power - 1, power, power + 1 })
            sizes.push_back(size);
    return sizes;
}

template<typename TestBlock, std::size_t Arity>
void expect_arity_round_trips_and_canonical_trees()
{
    SCOPED_TRACE(::testing::Message() << "Arity " << Arity << ", " << sizeof(TestBlock) << "-byte blocks");
    auto rng = std::mt19937_64 { Arity };
    auto set = TreeBitsetSet<Row, Arity> {};
    for (const auto size : arity_sizes<Arity>())
    {
        // Sparse blocks, so that zero subtrees occur at every level.
        auto blocks = std::vector<TestBlock>(size);
        for (auto& block : blocks)
            block = (rng() % 3 == 0) ? TestBlock(rng() | 1) : TestBlock { 0 };
        blocks.back() = TestBlock { 1 };

        const auto index = set.insert_blocks(blocks).first;
        auto output = std::vector<TestBlock>(size);
        set.read_blocks(index, output);
        EXPECT_EQ(output, blocks);
        EXPECT_EQ(set.insert_blocks(blocks).first, index);

        // Building the same bitset from the empty bitset by flips gives the same tree.
        auto flips = std::vector<BlockFlip> {};
        for (std::uint32_t i = 0; i < size; ++i)
            if (blocks[i] != TestBlock { 0 })
                flips.push_back(BlockFlip { i, blocks[i] });
        EXPECT_EQ(set.insert_flips(urd::repr::tree::empty_handle(), flips).first, index);
    }
}

TEST(CommonTreeBitsetSetTest, RoundTripsAndCanonicalTreesForArities)
{
    expect_arity_round_trips_and_canonical_trees<Block, 2>();
    expect_arity_round_trips_and_canonical_trees<Block, 4>();
    expect_arity_round_trips_and_canonical_trees<Block, 8>();
}

template<typename TestBlock, std::size_t Arity>
void expect_random_delta_chains_match_full_insert()
{
    SCOPED_TRACE(::testing::Message() << "Arity " << Arity << ", " << sizeof(TestBlock) << "-byte blocks");
    using Flip = BlockFlip;

    auto rng = std::mt19937_64 { 7 * Arity };
    auto set = TreeBitsetSet<Row, Arity> {};

    for (const std::uint32_t universe : { 1u, 3u, static_cast<std::uint32_t>(Arity + 1), 200u, 5000u })
    {
        for (std::size_t chain = 0; chain < 10; ++chain)
        {
            auto words = std::map<std::uint32_t, TestBlock> {};
            auto index = urd::repr::tree::empty_handle();
            auto position = std::uniform_int_distribution<std::uint32_t>(0, universe - 1);
            auto num_flips = std::uniform_int_distribution<std::size_t>(0, 6);

            for (std::size_t step = 0; step < 40; ++step)
            {
                auto flips = std::map<std::uint32_t, TestBlock> {};
                for (std::size_t k = num_flips(rng); k > 0; --k)
                    flips[position(rng)] ^= TestBlock { 1 } << (rng() % std::numeric_limits<TestBlock>::digits);

                auto flip_list = std::vector<Flip> {};
                for (const auto& [p, mask] : flips)
                {
                    if (mask == 0)
                        continue;
                    flip_list.push_back(Flip { p, mask });
                    words[p] ^= mask;
                    if (words[p] == 0)
                        words.erase(p);
                }

                auto blocks = std::vector<TestBlock>(words.empty() ? 0 : words.rbegin()->first + 1);
                for (const auto& [p, block] : words)
                    blocks[p] = block;

                const auto nodes_before = urd::testing::inspect::num_nodes(set);
                const auto bits = static_cast<std::size_t>(std::countr_zero(Arity));
                const auto levels = blocks.empty() ? std::size_t { 0 } : (static_cast<std::size_t>(std::bit_width(blocks.size())) + bits - 1) / bits + 1;
                index = set.insert_flips(index, flip_list).first;

                // Changing a block and growing or shrinking each rebuild at most one path.
                EXPECT_LE(urd::testing::inspect::num_nodes(set) - nodes_before, (flip_list.size() + 2) * (levels + 1));
                auto output = std::vector<TestBlock>(index.size);
                set.read_blocks(index, output);
                EXPECT_EQ(output, blocks);
                EXPECT_EQ(index, set.insert_blocks(blocks).first);
            }
        }
    }
}

TEST(CommonTreeBitsetSetTest, RandomDeltaChainsMatchFullInsertForArities)
{
    expect_random_delta_chains_match_full_insert<Block, 2>();
    expect_random_delta_chains_match_full_insert<Block, 4>();
    expect_random_delta_chains_match_full_insert<Block, 8>();
}

}  // namespace
}  // namespace urd::repr::tests
