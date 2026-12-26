// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// Pools: rows identified by the handles insert gives. Each pool is checked against the rows it was given through
// random inserts and clears: equal rows get equal handles, and every handle gives its row back.

#include "urd/repr/pools/pools.hpp"

#include "names.hpp"
#include "urd/elements/children.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/flat_containers.hpp"
#include "urd/elements/hash.hpp"
#include "urd/elements/keyed.hpp"
#include "urd/elements/view.hpp"
#include "urd/format.hpp"
#include "urd/repr/maps/bidirectional_csr.hpp"
#include "urd/repr/maps/csr_multimap.hpp"
#include "urd/repr/maps/dense_multimap.hpp"
#include "urd/repr/maps/index_map.hpp"
#include "urd/repr/maps/ordered_map.hpp"
#include "urd/repr/maps/std_map.hpp"
#include "urd/repr/partitions/disjoint_sets.hpp"
#include "urd/repr/pools/tree.hpp"
#include "urd/repr/records/arena.hpp"
#include "urd/repr/records/records.hpp"
#include "urd/repr/sequences/flat_sequence.hpp"
#include "urd/repr/sequences/jagged.hpp"
#include "urd/repr/sequences/row_pool.hpp"
#include "urd/repr/sequences/segmented.hpp"
#include "urd/repr/sequences/sequence.hpp"
#include "urd/repr/slots/slots.hpp"
#include "urd/repr/values/dense_set.hpp"
#include "urd/repr/values/sparse_set.hpp"
#include "urd/repr/values/std_set.hpp"
#include "urd/repr/wrappers/layer.hpp"
#include "urd/repr/wrappers/layered_pool.hpp"
#include "urd/repr/wrappers/multi_index_pool.hpp"
#include "urd/repr/wrappers/recycling.hpp"
#include "urd/store.hpp"
#include "urd/testing/inspect.hpp"
#include "verify.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <concepts>
#include <cstdint>
#include <gtest/gtest.h>
#include <random>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

using urd::Pool;
using urd::pool;
using urd::Sequence;
using urd::Set;
using urd::Store;

namespace
{

template<typename P>
class Pools : public testing::Test
{
};

using Containers = testing::Types<urd::repr::RowInterner<std::vector<int>>,
                                  Pool<Sequence<int, urd::frozen>>,
                                  Pool<Set<int, urd::dense, urd::frozen>>,
                                  Pool<Set<int, urd::sorted>, urd::monotone>,
                                  urd::repr::TreeVectorSet<std::vector<int>>,
                                  urd::repr::TreeVectorSet<std::vector<double>, 2>,
                                  Pool<Sequence<int, urd::frozen>, urd::structural_sharing>,
                                  Pool<Sequence<double, urd::frozen>, urd::structural_sharing>,
                                  Pool<Sequence<int, urd::frozen>, urd::zero_subtrees>,
                                  urd::repr::TreeBitsetSet<urd::repr::DenseSet<int>>,
                                  urd::repr::TreeBitsetSet<urd::repr::DenseSet<int>, 2>,
                                  Pool<Set<int, urd::dense, urd::frozen>, urd::structural_sharing>,
                                  Pool<Sequence<int, urd::frozen>, urd::concurrent>,
                                  Pool<Sequence<int, urd::frozen>, urd::structural_sharing, urd::concurrent>,
                                  Pool<Sequence<int, urd::frozen>, urd::zero_subtrees, urd::concurrent>,
                                  Pool<Set<int, urd::dense, urd::frozen>, urd::structural_sharing, urd::concurrent>,
                                  urd::repr::LayeredPool<urd::repr::RowInterner<std::vector<int>>>,
                                  Pool<Sequence<int, urd::frozen>, urd::monotone, urd::layered>,
                                  Pool<Set<int, urd::dense, urd::frozen>, urd::layered, urd::concurrent>>;
TYPED_TEST_SUITE(Pools, Containers, urd::test::Names);

/// A trivially copyable record: its own block of bytes, interned in memory.
struct Point
{
    int x = 0;
    int y = 0;

    Point() = default;

    explicit Point(int drawn) : x(drawn % 5), y(drawn / 5) {}

    using identifying_members = urd::Members<&Point::x, &Point::y>;

    static constexpr auto cista_members() noexcept { return urd::Members<&Point::x, &Point::y> {}; }
};

/// A record with a string: serialized by cista into the arena.
struct Named
{
    urd::flat_string name;
    std::uint32_t arity = 0;

    Named() = default;

    explicit Named(int drawn) : name(std::string_view(std::string(static_cast<std::size_t>(drawn % 4), 'a'))), arity(static_cast<std::uint32_t>(drawn / 4)) {}

    using identifying_members = urd::Members<&Named::name, &Named::arity>;

    static constexpr auto cista_members() noexcept { return urd::Members<&Named::name, &Named::arity> {}; }
};

/// A trivially copyable record without cista_members: only the in-memory interners store it.
struct Plain
{
    int x = 0;

    Plain() = default;

    explicit Plain(int drawn) : x(drawn) {}

    using identifying_members = urd::Members<&Plain::x>;
};

static_assert(std::is_trivially_copyable_v<Point> && !std::is_trivially_copyable_v<Named>);

template<typename P>
class Records : public testing::Test
{
};

using RecordPools = testing::Types<urd::repr::RecordInterner<Point>,
                                   urd::repr::RecordInterner<Point, false, true>,
                                   urd::repr::RecordInterner<Point, true>,
                                   urd::repr::ValueInterner<Point>,
                                   urd::repr::ValueInterner<Named, false, true>,
                                   urd::repr::ValueInterner<Named, true>,
                                   Pool<Point>,
                                   Pool<Named, urd::concurrent>,
                                   urd::repr::ArenaInterner<Named>,
                                   urd::repr::ArenaInterner<Named, true>,
                                   urd::repr::ArenaInterner<Point>,
                                   Pool<Point, urd::flat>,
                                   Pool<Point, urd::flat, urd::monotone>,
                                   Pool<Point, urd::flat, urd::concurrent>,
                                   Pool<Plain, urd::flat, urd::stable_refs>,
                                   Pool<Named, urd::flat>,
                                   Pool<Named, urd::flat, urd::monotone, urd::concurrent>,
                                   urd::repr::LayeredPool<urd::repr::RecordInterner<Point, false, true>>,
                                   urd::repr::LayeredPool<urd::repr::ArenaInterner<Named, true>>,
                                   Pool<Plain, urd::flat, urd::stable_refs, urd::layered>,
                                   Pool<Point, urd::flat, urd::monotone, urd::layered>,
                                   Pool<Named, urd::flat, urd::layered, urd::concurrent>>;
TYPED_TEST_SUITE(Records, RecordPools, urd::test::Names);

}  // namespace

// Values interned whole, where the request does not ask for flat: the value interner, whatever the value.
static_assert(std::same_as<Pool<Point>::representation, urd::repr::Numbered<urd::repr::ValueInterner<Point>>>);
static_assert(std::same_as<Pool<Named, urd::stable_refs>::representation, urd::repr::Numbered<urd::repr::ValueInterner<Named, false, true>>>);
static_assert(std::same_as<Pool<std::string>::representation, urd::repr::Numbered<urd::repr::ValueInterner<std::string>>>);
// Records stored flat: trivially copyable ones in memory, the others serialized into an arena; thread-safe on request.
static_assert(std::same_as<Pool<Point, urd::flat>::representation, urd::repr::Numbered<urd::repr::RecordInterner<Point>>>);
static_assert(std::same_as<Pool<Point, urd::flat, urd::concurrent>::representation, urd::repr::Numbered<urd::repr::RecordInterner<Point, true>>>);
// Records that never move, without the lock: the interner over segments; a record cista can serialize takes the
// arena, which never moves a block either.
static_assert(std::same_as<Pool<Plain, urd::flat, urd::stable_refs>::representation, urd::repr::Numbered<urd::repr::RecordInterner<Plain, false, true>>>);
static_assert(std::same_as<Pool<Point, urd::flat, urd::stable_refs>::representation, urd::repr::Numbered<urd::repr::ArenaInterner<Point>>>);
static_assert(std::same_as<Pool<Plain, urd::flat, urd::stable_refs, urd::layered>::representation,
                           urd::repr::Numbered<urd::repr::LayeredPool<urd::repr::RecordInterner<Plain, false, true>>>>);
static_assert(std::same_as<Pool<Named, urd::flat>::representation, urd::repr::Numbered<urd::repr::ArenaInterner<Named>>>);
static_assert(std::same_as<Pool<Named, urd::flat, urd::concurrent>::representation, urd::repr::Numbered<urd::repr::ArenaInterner<Named, true>>>);
// Layered pools: the interners that never move a record, over a parent, indices continuing after the parent's.
static_assert(std::same_as<Pool<Point, urd::flat, urd::monotone, urd::layered>::representation,
                           urd::repr::Numbered<urd::repr::LayeredPool<urd::repr::ArenaInterner<Point>>>>);
static_assert(std::same_as<Pool<Named, urd::flat, urd::layered, urd::concurrent>::representation,
                           urd::repr::Numbered<urd::repr::LayeredPool<urd::repr::ArenaInterner<Named, true>>>>);
static_assert(
    std::same_as<Pool<Sequence<int, urd::frozen>, urd::layered>::representation, urd::repr::LayeredPool<urd::repr::RowInterner<Sequence<int, urd::frozen>>>>);
// A flat pool is counted and read by index, as its records are whole; its handle is the index.
static_assert(std::same_as<Pool<Named, urd::flat>::handle_type, urd::index<Named>>);

TYPED_TEST(Records, KeepsEachDistinctRecordOnceThroughRandomOperations)
{
    for (unsigned seed = 0; seed < 32; ++seed)
    {
        auto pool = urd::test::make_empty<TypeParam>();
        const auto found = urd::verify(std::move(pool), seed, 300);
        EXPECT_FALSE(found) << found.value_or("");
    }
}

// Without structural_sharing, each row is stored once, in full.
static_assert(std::same_as<Pool<Sequence<int, urd::frozen>>::representation, urd::repr::RowInterner<Sequence<int, urd::frozen>>>);
// With it, sequence rows are trees whose equal subtrees are stored once.
static_assert(std::same_as<Pool<Sequence<int, urd::frozen>, urd::structural_sharing>::representation, urd::repr::TreeVectorSet<Sequence<int, urd::frozen>>>);
// Rows that are sets of indices are bitset trees, with zero subtrees left out.
// Only where the request says so are all-zero subtrees left out, and rows inserted at another length by their writes.
static_assert(
    std::same_as<Pool<Sequence<int, urd::frozen>, urd::zero_subtrees>::representation, urd::repr::TreeVectorSet<Sequence<int, urd::frozen>, 4, false, true>>);
static_assert(std::same_as<Pool<Set<int, urd::dense, urd::frozen>, urd::structural_sharing>::representation,
                           urd::repr::TreeBitsetSet<Set<int, urd::dense, urd::frozen>>>);
// Thread-safe where asked: the same pools over concurrent tables.
static_assert(std::same_as<Pool<Sequence<int, urd::frozen>, urd::concurrent>::representation, urd::repr::RowInterner<Sequence<int, urd::frozen>, true>>);
static_assert(std::same_as<Pool<Set<int, urd::dense, urd::frozen>, urd::structural_sharing, urd::concurrent>::representation,
                           urd::repr::TreeBitsetSet<Set<int, urd::dense, urd::frozen>, 4, true>>);
// A pool is not iterated: it is reached by handle. It is counted (size: the units it stores): its rows, its handles
// 0..size()-1; or, where it shares nodes between rows (structural_sharing), its nodes (no list of rows is kept).
template<typename P>
concept iterable = requires(P pool) { pool.begin(); };
template<typename P>
concept sized = requires(P pool) { pool.size(); };
static_assert(!iterable<Pool<Sequence<int, urd::frozen>>> && sized<Pool<Sequence<int, urd::frozen>>>
              && sized<Pool<Sequence<int, urd::frozen>, urd::structural_sharing>>);

// Erase moves the last row into the erased one's handle and says which handle it had, so whatever keeps handles
// (postings over the rows, yggdrasil's swap-erase) follows it.
TEST(Pools, EraseMovesTheLastRowIn)
{
    auto rows = Pool<Sequence<int, urd::frozen>>();
    const auto a = rows.insert({ 1 }).first;
    const auto b = rows.insert({ 2 }).first;
    const auto c = rows.insert({ 3 }).first;
    EXPECT_EQ(rows.erase(a), c);  // {3} moves into a's handle
    EXPECT_EQ(rows.size(), 2U);
    EXPECT_TRUE(std::ranges::equal(rows.get(a), std::vector { 3 }));
    EXPECT_EQ(rows.find({ 3 }), a);
    EXPECT_TRUE(is_none(rows.find({ 1 })));
    EXPECT_TRUE(is_none(rows.erase(b)));  // the last row: nothing moves
    EXPECT_EQ(rows.size(), 1U);
    EXPECT_EQ(rows.insert({ 2 }), std::pair(b, true));  // stored again, at the next handle
}

template<typename P>
concept erasable = requires(P pool, typename P::handle_type handle) { pool.erase(handle); };
static_assert(erasable<Pool<Sequence<int, urd::frozen>>> && !erasable<Pool<Sequence<int, urd::frozen>, urd::monotone>>
              && !erasable<Pool<Sequence<int, urd::frozen>, urd::structural_sharing>> && !erasable<Pool<Sequence<int, urd::frozen>, urd::concurrent>>
              && !erasable<Pool<Sequence<int, urd::frozen>, urd::layered>>);

// A pool that shares nodes finds what it can build from them: the rows inserted, and their parts.
TEST(Pools, FindWithSharing)
{
    auto rows = Pool<Sequence<int, urd::frozen>, urd::structural_sharing>();
    const auto [whole, stored] = rows.insert({ 1, 2, 3, 4, 5, 6, 7, 8 });
    EXPECT_TRUE(stored);
    const auto memory = urd::memory_usage(rows);
    EXPECT_EQ(rows.find({ 1, 2, 3, 4, 5, 6, 7, 8 }), whole);
    EXPECT_FALSE(is_none(rows.find({ 1, 2, 3, 4 })));  // the first half is a node of the whole
    EXPECT_TRUE(is_none(rows.find({ 4, 3, 2, 1 })));
    EXPECT_EQ(urd::memory_usage(rows), memory);
    EXPECT_EQ(rows.insert({ 1, 2, 3, 4 }), std::pair(rows.find({ 1, 2, 3, 4 }), false));
    EXPECT_EQ(urd::memory_usage(rows), memory);  // inserting a found row stores nothing, and says so
}

namespace
{
/// A row looked up as another row with some of its elements written: what inserting it would give, nothing stored.
template<typename Rows>
void expect_find_by_writes()
{
    auto rows = Rows();
    const auto base = rows.insert({ 1, 2, 3, 4, 5, 6, 7, 8 }).first;
    const auto writes = std::vector<urd::Write<int>> { { 2, 9 }, { 7, 0 } };
    const auto memory = urd::memory_usage(rows);
    EXPECT_TRUE(is_none(rows.find(base, std::span<const urd::Write<int>>(writes))));
    EXPECT_EQ(urd::memory_usage(rows), memory);
    const auto written = rows.insert({ 1, 2, 9, 4, 5, 6, 7, 0 }).first;
    EXPECT_EQ(rows.find(base, std::span<const urd::Write<int>>(writes)), written);
    EXPECT_EQ(rows.find(base, std::span<const urd::Write<int>> {}), base);
}
}  // namespace

TEST(Pools, FindByWrites)
{
    expect_find_by_writes<Pool<Sequence<int, urd::frozen>>>();
    expect_find_by_writes<Pool<Sequence<int, urd::frozen>, urd::concurrent>>();
    expect_find_by_writes<Pool<Sequence<int, urd::frozen>, urd::structural_sharing>>();
    expect_find_by_writes<Pool<Sequence<int, urd::frozen>, urd::structural_sharing, urd::concurrent>>();
    expect_find_by_writes<Pool<Sequence<int, urd::frozen>, urd::zero_subtrees>>();
    expect_find_by_writes<Pool<Sequence<int, urd::frozen>, urd::zero_subtrees, urd::concurrent>>();
}

TEST(Pools, FindByWritesAtAnotherLength)
{
    auto rows = Pool<Sequence<int, urd::frozen>, urd::zero_subtrees, urd::concurrent>();
    const auto base = rows.insert({ 1, 2, 3, 4, 5 }).first;
    const auto writes = std::vector<urd::Write<int>> { { 1, 9 }, { 8, 7 } };
    EXPECT_TRUE(is_none(rows.find(base, writes, 9)));
    const auto longer = rows.insert(base, writes, 9).first;
    EXPECT_EQ(rows.find(base, writes, 9), longer);
    EXPECT_EQ(rows.find({ 1, 9, 3, 4, 5, 0, 0, 0, 7 }), longer);
    const auto flips = std::vector<urd::block_flip> { { 1, 0b1011 }, { 8, 7 } };
    EXPECT_EQ(rows.find_flips(base, flips, 9), longer);
    EXPECT_EQ(rows.insert_flips(base, flips, 9).first, longer);
    EXPECT_EQ(rows.insert(longer, {}, 3).first, rows.insert({ 1, 9, 3 }).first);
    EXPECT_EQ(rows.insert(longer, {}, 0).first, rows.insert(std::vector<int>()).first);
}

// The children per node a request asks for: any power of two, 4 without.
TEST(Pools, TreesOfAnyArity)
{
    using Binary = Pool<Sequence<int, urd::frozen>, urd::structural_sharing, urd::tree_arity<2>>;
    static_assert(std::same_as<Binary::representation, urd::repr::TreeVectorSet<Sequence<int, urd::frozen>, 2>>);
    static_assert(std::same_as<Pool<Sequence<int, urd::frozen>, urd::zero_subtrees, urd::tree_arity<2>, urd::concurrent>::representation,
                               urd::repr::TreeVectorSet<Sequence<int, urd::frozen>, 2, true, true>>);
    static_assert(std::same_as<Pool<Set<int, urd::dense, urd::frozen>, urd::structural_sharing, urd::tree_arity<2>>::representation,
                               urd::repr::TreeBitsetSet<Set<int, urd::dense, urd::frozen>, 2>>);
    static_assert(std::same_as<Pool<Sequence<int, urd::frozen>, urd::structural_sharing, urd::tree_arity<256>>::representation,
                               urd::repr::TreeVectorSet<Sequence<int, urd::frozen>, 256>>);
    auto rows = Binary();
    const auto base = rows.insert({ 1, 2, 3, 4 }).first;
    EXPECT_EQ(rows.size(), 3U);  // two pairs and their root
    const auto written = rows.insert(base, std::vector<urd::Write<int>> { { 3, 9 } }).first;
    EXPECT_EQ(rows.size(), 5U);  // the pair written and the root
    EXPECT_EQ(rows.find({ 1, 2, 3, 9 }), written);
}

TEST(Pools, FindByFlips)
{
    using Flip = urd::block_flip;
    auto rows = Pool<Set<std::uint32_t, urd::dense, urd::sorted>, urd::structural_sharing, urd::concurrent>();
    const auto base = rows.insert_blocks(std::vector<std::uint32_t> { 1, 2, 3 }).first;
    const auto flips = std::array<Flip, 1> { Flip { 1, 6 } };
    const auto memory = urd::memory_usage(rows);
    EXPECT_TRUE(is_none(rows.find_flips(base, flips)));
    EXPECT_EQ(urd::memory_usage(rows), memory);
    const auto flipped = rows.insert_flips(base, flips).first;
    EXPECT_EQ(rows.find_flips(base, flips), flipped);
    EXPECT_EQ(rows.find_blocks(std::vector<std::uint32_t> { 1, 4, 3 }), flipped);
}

TYPED_TEST(Pools, GivesEqualRowsEqualHandlesThroughRandomOperations)
{
    for (unsigned seed = 0; seed < 32; ++seed)
    {
        const auto found = urd::verify(TypeParam(), seed, 300);
        EXPECT_FALSE(found) << found.value_or("");
    }
}

// A set row is equal whatever order its elements came in.
TEST(Pools, SetRowsAreEqualInAnyOrder)
{
    auto facts = Pool<Set<int, urd::dense, urd::frozen>>();
    const auto first = facts.insert({ 3, 1, 4 }).first;
    const auto second = facts.insert(std::vector<int> { 4, 3, 1, 1 }).first;
    EXPECT_EQ(first, second);
    EXPECT_NE(first, facts.insert({ 3, 1 }).first);
    EXPECT_EQ(facts.row_size(first), 3U);
    EXPECT_TRUE(facts.get(first).contains(4));
}

// A row written in k positions of n adds at most k nodes per level of the tree: the paths to the root, no more.
TEST(Pools, WritesShareAllButTheirPaths)
{
    auto random = std::mt19937(31);
    for (const std::uint32_t size : { 1U, 2U, 5U, 64U, 1000U })
    {
        auto pool = urd::repr::TreeVectorSet<std::vector<std::uint32_t>>();
        auto values = std::vector<std::uint32_t>(size);
        std::ranges::generate(values, [&random] { return static_cast<std::uint32_t>(random() % 1000); });
        const auto base = pool.insert(values).first;
        const auto levels = (static_cast<std::size_t>(std::bit_width(size)) + 1) / 2 + 1;  // ⌈log₄ size⌉ + 1, generously
        for (int round = 0; round < 20; ++round)
        {
            auto writes = std::vector<urd::Write<std::uint32_t>>();
            for (std::uint32_t position = 0; position < size; ++position)
                if (random() % 50 == 0)
                    writes.push_back({ position, static_cast<std::uint32_t>(random()) });
            const auto before = urd::testing::inspect::num_nodes(pool);
            const auto written = pool.insert(base, writes).first;
            EXPECT_LE(urd::testing::inspect::num_nodes(pool) - before, writes.size() * levels);
            auto expected = values;
            for (const auto& write : writes)
                expected[write.position] = write.value;
            EXPECT_EQ(written, pool.insert(expected).first);
        }
    }
}

namespace
{

template<typename P>
class Slots : public testing::Test
{
};

using SlotContainers = testing::Types<urd::repr::SlotVector<int>, urd::repr::SlotVector<int, true>, urd::Slots<int>, urd::Slots<int, urd::concurrent>>;
TYPED_TEST_SUITE(Slots, SlotContainers, urd::test::Names);

}  // namespace

// Without unique, a pool hands out a new slot per insert: a SlotVector, thread-safe where asked.
static_assert(std::same_as<urd::Slots<int>::representation, urd::repr::SlotVector<int>>);
static_assert(std::same_as<urd::Slots<int, urd::concurrent>::representation, urd::repr::SlotVector<int, true>>);
static_assert(urd::has<urd::Slots<int, urd::stable_refs>, urd::stable_refs>);

TYPED_TEST(Slots, KeepsElementsInPlaceAndReusesFreedSlots)
{
    for (unsigned seed = 0; seed < 32; ++seed)
    {
        const auto found = urd::verify(TypeParam(), seed, 1000);
        EXPECT_FALSE(found) << found.value_or("");
    }
}

// A scratch buffer per task: returned and handed out again, it keeps its storage, so reuse allocates nothing.
TEST(Slots, AReturnedElementIsHandedOutAgainAsItIs)
{
    auto buffers = urd::Slots<std::vector<int>>();
    auto first = buffers.make_unique();
    first->assign(1000, 7);
    const auto* slot = first.get();
    first.reset();
    const auto again = buffers.make_unique();
    EXPECT_EQ(again.get(), slot);
    EXPECT_GE(again->capacity(), 1000U);
    EXPECT_EQ(buffers.size(), 1U);
}

// A pool of rows of dense indices lends them out as their bits (rows of elements as spans: tests/unit/store/row_pools.cpp);
// views taken early still show their rows after many more inserts.
TEST(Pools, ViewsLendTheStoredRows)
{
    auto random = std::mt19937(53);
    const auto row = [&random]
    {
        auto elements = std::vector<int>(std::uniform_int_distribution<std::size_t>(0, 20)(random));
        for (auto& each : elements)
            each = std::uniform_int_distribution<int>(0, 300)(random);
        return elements;
    };
    {
        using Set = urd::Set<int, urd::dense, urd::frozen>;
        auto pool = urd::Pool<Set>();
        static_assert(std::same_as<decltype(pool)::representation, urd::repr::RowInterner<Set>>);
        auto handles = std::vector<decltype(pool)::handle_type>();
        auto views = std::vector<decltype(pool.at(handles.front()))>();
        for (int each = 0; each < 2000; ++each)
        {
            handles.push_back(pool.insert(row()).first);
            views.push_back(pool.at(handles.back()));
        }
        for (std::size_t each = 0; each < handles.size(); ++each)
        {
            const auto held = pool.get(handles[each]);
            auto bits = std::vector<int>();
            const auto& view = views[each];
            for (auto at = view.find_first(); at != std::remove_cvref_t<decltype(view)>::npos; at = view.find_next(at))
                bits.push_back(static_cast<int>(at));
            ASSERT_TRUE(std::ranges::equal(bits, held)) << each;
        }
        // Equal sets, whatever their elements' order or repeats, are one row.
        EXPECT_EQ(pool.insert(std::vector<int> { 5, 3, 3, 200 }).first, pool.insert(std::vector<int> { 200, 5, 3 }).first);
    }
}

namespace
{

/// A record whose members are what views resolve: text, indices, a variant.
struct Owner
{
    urd::flat_string name;

    using identifying_members = urd::Members<&Owner::name>;

    static constexpr auto cista_members() noexcept { return urd::Members<&Owner::name> {}; }
};

struct Item
{
    urd::flat_string name;
    urd::Sequence<urd::index<Owner>, urd::flat> owners;
    urd::flat_variant<urd::index<Owner>, int> alternative;

    using identifying_members = urd::Members<&Item::name, &Item::owners, &Item::alternative>;

    static constexpr auto cista_members() noexcept { return urd::Members<&Item::name, &Item::owners, &Item::alternative> {}; }
};

using Owners = Pool<Owner, urd::flat, urd::monotone>;
using Items = Pool<Item, urd::flat, urd::monotone>;

struct Shop
{
    Owners owners { urd::layer { 0 } };
    Items items { urd::layer { 0 } };

    [[nodiscard]] const Owner& operator[](urd::index<Owner> at) const { return owners[at]; }

    [[nodiscard]] const Item& operator[](urd::index<Item> at) const { return items[at]; }

    [[nodiscard]] std::size_t layer() const { return owners.layer(); }

    [[nodiscard]] urd::index_view<Owner, Shop> view(urd::index<Owner> at) const { return { at, this }; }

    [[nodiscard]] urd::index_view<Item, Shop> view(urd::index<Item> at) const { return { at, this }; }
};

}  // namespace

TEST(Records, ViewsResolveFlatMembers)
{
    auto shop = Shop();
    auto owner = Owner();
    owner.name = urd::flat_string(std::string_view("ann"));
    const auto ann = shop.owners.insert(owner).first;
    auto item = Item();
    item.name = urd::flat_string(std::string_view("lamp"));
    item.owners.push_back(ann);
    item.alternative = ann;
    const auto lamp = shop.items.insert(item).first;
    EXPECT_EQ(shop.items.insert(item).first, lamp);
    EXPECT_EQ(shop.items.find(item), lamp);
    EXPECT_TRUE(shop.items.contains(lamp));

    EXPECT_EQ(shop.items.view(lamp).member<&Item::name>(), "lamp");  // the Store alone reads members that are no index
    const auto whole = urd::index_view<Item, Shop>(lamp, &shop);     // the shop resolves owners too
    EXPECT_EQ(whole.member<&Item::owners>()[0].member<&Owner::name>(), "ann");
    EXPECT_EQ((std::get<urd::index_view<Owner, Shop>>(whole.member<&Item::alternative>()).member<&Owner::name>()), "ann");
}

namespace
{
/// Tags of a key of two parts: a relation and a row of it.
struct KeyRelation
{
};

struct KeyRow
{
};
}  // namespace

using RowKey = urd::key<KeyRelation, KeyRow>;

namespace
{
/// A record holding a key and a string: serialized by cista, the key part by part.
struct Keyed
{
    urd::flat_string label;
    RowKey row;

    using identifying_members = urd::Members<&Keyed::label, &Keyed::row>;

    static constexpr auto cista_members() noexcept { return urd::Members<&Keyed::label, &Keyed::row> {}; }
};
}  // namespace

static_assert(std::is_trivially_copyable_v<RowKey>);
static_assert(sizeof(urd::index<KeyRow>) == 4 && std::is_trivially_copyable_v<urd::index<KeyRow>>);

TEST(Key, ComparesHashesAndWritesPartByPart)
{
    const auto a = RowKey(urd::index<KeyRelation>(1), urd::index<KeyRow>(7));
    const auto b = RowKey(urd::index<KeyRelation>(2), urd::index<KeyRow>(0));
    EXPECT_EQ(a.get<KeyRelation>(), urd::index<KeyRelation>(1));
    EXPECT_EQ(a.get<KeyRow>(), urd::index<KeyRow>(7));
    EXPECT_EQ(urd::index<KeyRow>(3).get<KeyRow>(), urd::index<KeyRow>(3));  // an index is a key of one part
    EXPECT_LT(a, b);                                                        // the first part first
    EXPECT_EQ(a, RowKey(urd::index<KeyRelation>(1), urd::index<KeyRow>(7)));
    EXPECT_EQ(urd::Hash<RowKey> {}(a), urd::Hash<RowKey> {}(RowKey(urd::index<KeyRelation>(1), urd::index<KeyRow>(7))));
    EXPECT_NE(urd::Hash<RowKey> {}(a), urd::Hash<RowKey> {}(b));
    EXPECT_TRUE(RowKey().is_none());
    EXPECT_FALSE(a.is_none());
    EXPECT_EQ(fmt::format("{}", a), "<1,7>");
}

namespace
{
/// An item numbered in its group's own pool: the record a key<KeyRelation, NestItem> names.
struct NestItem
{
    using storage = urd::interned;
};
}  // namespace

template<>
struct urd::data<NestItem>
{
    /// Its key's last part, written by its store at insertion (a record holds its whole key).
    urd::key<NestItem> index;
    int weight = 0;

    data() = default;

    explicit data(int weight_) : index(), weight(weight_) {}

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    using fields = urd::Fields<urd::field<"weight", &data::weight>>;

    [[nodiscard]] urd::key<NestItem> key() const noexcept { return urd::key<NestItem>(index); }
};

template<typename V>
struct urd::view_mixin<NestItem, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) weight() const { return member<&record_of<V>::weight>(*this); }
};

/// A group's items: a numbered pool of records (urd::layer, no default constructor), layered (an innermost container:
/// urd::HoldsRecordsOf).
using NestItems = Store<pool<urd::data<NestItem>, urd::index<NestItem>>, urd::flat, urd::layered>;
/// Items in nested containers: a group's index selects its items, an item's index numbers the item there. A layer's
/// own items of a group are a pool built in place over the parent layer's pool of the group (urd::repr::Layered), so
/// that their numbering continues the parent's.
using NestGroups = urd::Map<urd::index<KeyRelation>, NestItems, urd::dense, urd::layered>;
static_assert(!std::default_initializable<NestItems>);
// A lookup hands out its record by value: a record_ref (the default stored_ref), trivially copyable.
static_assert(std::same_as<decltype(urd::record_at(std::declval<const NestItems&>(), urd::index<NestItem>())), urd::stored_ref<NestItem>>);
static_assert(std::same_as<urd::stored_ref<NestItem>, urd::record_ref<NestItem>> && std::is_trivially_copyable_v<urd::record_ref<NestItem>>);
static_assert(urd::HoldsRecordsOf<NestItems, NestItem> && urd::SelectsBy<NestGroups, KeyRelation>);

TEST(Key, ARecordIsFoundByFoldingOverTheKeysParts)
{
    using ItemKey = urd::key<KeyRelation, NestItem>;
    const auto group = urd::index<KeyRelation>(2);
    auto groups = NestGroups();
    groups.try_emplace(group);
    auto& items = *groups.own_value(group);
    const auto first = items.insert(urd::data<NestItem> { 5 }).first;
    const auto second = items.insert(urd::data<NestItem> { 8 }).first;
    EXPECT_EQ(urd::record_at(groups, ItemKey(group, first))->weight, 5);
    EXPECT_EQ(urd::record_at(groups, ItemKey(group, second))->weight, 8);
    EXPECT_EQ(&*urd::record_at(items, second), &items[second]);  // an index: the innermost container's own lookup
    EXPECT_TRUE(urd::contains_key(groups, ItemKey(group, second)));
    EXPECT_FALSE(urd::contains_key(groups, ItemKey(group, urd::index<NestItem>(2))));
    EXPECT_FALSE(urd::contains_key(groups, ItemKey(urd::index<KeyRelation>(3), first)));  // no group 3
    EXPECT_THROW((void) urd::record_at(groups, ItemKey(urd::index<KeyRelation>(3), first)), std::out_of_range);

    // Over a parent: a group the child never wrote is read from the parent; one it writes to has its own pool, built
    // over the parent's, whose numbering continues the parent's.
    auto child = NestGroups();
    child.layer_over(&groups);
    EXPECT_EQ(urd::record_at(child, ItemKey(group, second))->weight, 8);
    child.try_emplace(group);
    auto& own = *child.own_value(group);
    EXPECT_EQ(own.layer(), items.layer() + 1);
    EXPECT_EQ(own.insert(urd::data<NestItem> { 5 }).first, first);  // the parent's record, found through the chain
    const auto third = own.insert(urd::data<NestItem> { 13 }).first;
    EXPECT_EQ(third, urd::index<NestItem>(2));
    EXPECT_EQ(urd::record_at(child, ItemKey(group, third))->weight, 13);
    EXPECT_EQ(&*urd::record_at(child, ItemKey(group, second)), &items[second]);  // the parent's record, in place
    EXPECT_FALSE(urd::contains_key(groups, ItemKey(group, third)));              // the parent knows nothing of it
}

namespace
{
/// Counts the records a layer holds itself (a counter of one layer, urd::CountsPerLayer).
struct CountOwnItems
{
    static constexpr bool per_layer = true;

    template<typename S>
    [[nodiscard]] std::size_t records(const S& store) const
    { return store.size() - store.base(); }
};
}  // namespace

TEST(Key, ALayerOwnsOnlyTheRecordsItHoldsItself)
{
    using ItemKey = urd::key<KeyRelation, NestItem>;
    const auto group = urd::index<KeyRelation>(2);
    auto groups = NestGroups();
    groups.try_emplace(group);
    const auto first = groups.own_value(group)->insert(urd::data<NestItem> { 5 }).first;

    // A layer without a pool of its own for the group holds the parent's record, but owns none of it.
    auto reader = NestGroups();
    reader.layer_over(&groups);
    EXPECT_TRUE(urd::contains_key(reader, ItemKey(group, first)));
    EXPECT_FALSE(urd::owns_key(reader, ItemKey(group, first)));
    EXPECT_TRUE(urd::owns_key(groups, ItemKey(group, first)));

    // A layer with its own pool owns what it stored, from its base on; the parent's records stay the parent's.
    auto writer = NestGroups();
    writer.layer_over(&groups);
    writer.try_emplace(group);
    const auto second = writer.own_value(group)->insert(urd::data<NestItem> { 8 }).first;
    EXPECT_TRUE(urd::owns_key(writer, ItemKey(group, second)));
    EXPECT_FALSE(urd::owns_key(writer, ItemKey(group, first)));
    EXPECT_FALSE(urd::owns_key(groups, ItemKey(group, second)));
    EXPECT_FALSE(urd::owns_key(writer, ItemKey(group, urd::index<NestItem>(7))));     // no layer holds it
    EXPECT_FALSE(urd::owns_key(writer, ItemKey(urd::index<KeyRelation>(3), first)));  // no group 3

    // A count of one layer's records counts its own pool alone: none where it has no pool, not the parent's.
    const auto prefix = urd::key<KeyRelation>(group);
    EXPECT_EQ(urd::count_at<ItemKey>(groups, prefix, CountOwnItems {}), 1U);
    EXPECT_EQ(urd::count_at<ItemKey>(reader, prefix, CountOwnItems {}), 0U);
    EXPECT_EQ(urd::count_at<ItemKey>(writer, prefix, CountOwnItems {}), 1U);
}

namespace
{
/// A family of stores, one per record type (here one, of items): a key of a kind first selects its kind's store.
struct NestFamily
{
    NestItems items = NestItems(urd::layer { 0 });

    template<std::same_as<NestItem> T>
    [[nodiscard]] const NestItems& get() const noexcept
    { return items; }
};
}  // namespace

static_assert(urd::SelectsStoreOf<NestFamily, NestItem> && !urd::HoldsRecordsOf<NestFamily, NestItem>);
static_assert(!urd::SelectsStoreOf<NestGroups, NestItem>);

TEST(Key, AFamilySelectsTheStoreOfTheKeysKindFirst)
{
    auto family = NestFamily();
    const auto at = family.items.insert(urd::data<NestItem> { 3 }).first;
    EXPECT_EQ(&*urd::record_at(family, at), &family.items[at]);  // the same fold: select the kind's store, then its lookup
    EXPECT_TRUE(urd::contains_key(family, at));
    EXPECT_FALSE(urd::contains_key(family, urd::index<NestItem>(1)));
    EXPECT_FALSE(urd::contains_key(family, urd::index<NestItem>()));  // none
}

namespace
{
/// A kind whose store keeps its records compressed, packed into a flat buffer, and names each by a handle there (where
/// its values start, how many), not by a number: its key's part holds that handle (urd::compressed_form).
struct Blob
{
    using storage = urd::interned;
};

struct BlobHandle
{
    std::uint32_t offset = std::numeric_limits<std::uint32_t>::max();
    std::uint32_t size = std::numeric_limits<std::uint32_t>::max();

    friend constexpr bool operator==(const BlobHandle&, const BlobHandle&) = default;

    using identifying_members = urd::Members<&BlobHandle::offset, &BlobHandle::size>;
};

/// What a lookup of a blob hands out: its values read in place from the store's buffer, by value.
struct BlobRef
{
    std::span<const int> values;
};
}  // namespace

/// A blob's store hands out its reader (BlobRef), its one field read from it, and names it by its handle.
template<>
struct urd::compressed_form<Blob>
{
    using ref = BlobRef;
    using key_value = BlobHandle;
    static constexpr key_value none = BlobHandle {};

    template<auto Member>
    [[nodiscard]] static std::span<const int> read(const BlobRef& stored) noexcept
    { return stored.values; }
};

template<>
struct urd::data<Blob>
{
    /// Its key, written by its store at insertion.
    urd::key<Blob> index;
    urd::Sequence<int, urd::flat> values;

    data() = default;

    explicit data(urd::Sequence<int, urd::flat> values_) : index(), values(std::move(values_)) {}

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    using fields = urd::Fields<urd::field<"values", &data::values>>;

    [[nodiscard]] urd::key<Blob> key() const noexcept { return urd::key<Blob>(index); }
};

template<typename V>
struct urd::view_mixin<Blob, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) values() const { return member<&record_of<V>::values>(*this); }
};

namespace
{
/// A store of blobs, each stored once, packed into one buffer and named by its handle there.
class BlobStore
{
    std::vector<int> m_buffer;
    std::vector<urd::key<Blob>> m_stored;

public:
    [[nodiscard]] urd::key<Blob> find(const urd::data<Blob>& content) const
    {
        for (const auto at : m_stored)
            if (std::ranges::equal((*this)[at].values, content.values))
                return at;
        return {};
    }

    template<typename Make>
    std::pair<urd::key<Blob>, bool> insert(const urd::data<Blob>& content, Make&& /*make*/)
    {
        if (const auto found = find(content); !found.is_none())
            return { found, false };
        const auto at = urd::key<Blob>(BlobHandle { static_cast<std::uint32_t>(m_buffer.size()), static_cast<std::uint32_t>(content.values.size()) });
        m_buffer.insert(m_buffer.end(), content.values.begin(), content.values.end());
        m_stored.push_back(at);
        return { at, true };
    }

    [[nodiscard]] BlobRef operator[](urd::key<Blob> at) const { return { std::span<const int>(m_buffer).subspan(at.value.offset, at.value.size) }; }

    [[nodiscard]] bool contains(urd::key<Blob> at) const { return std::ranges::find(m_stored, at) != m_stored.end(); }
};
}  // namespace

static_assert(!urd::NumberedKind<Blob> && urd::NumberedKind<NestItem>);
static_assert(std::same_as<urd::stored_ref<Blob>, BlobRef> && urd::CompressedField<&urd::data<Blob>::values, BlobRef>);
static_assert(std::is_trivially_copyable_v<urd::key<Blob>>);
static_assert(urd::HandsOutRecordsOf<BlobStore, Blob> && urd::ContainsKeysOf<BlobStore, Blob>);
static_assert(urd::InsertsRecordsOf<BlobStore, Blob> && urd::FindsRecordsOf<BlobStore, Blob>);

TEST(Key, AKeyMayHoldTheHandleItsStoreNamesARecordBy)
{
    auto store = BlobStore();
    auto first = urd::data<Blob> { urd::Sequence<int, urd::flat> { 1, 2, 3 } };
    auto second = urd::data<Blob> { urd::Sequence<int, urd::flat> { 4, 5 } };
    const auto [a, a_new] = urd::insert_at(store, urd::key<>(), first);
    const auto [b, b_new] = urd::insert_at(store, urd::key<>(), second);
    EXPECT_TRUE(a_new && b_new);
    EXPECT_EQ(first.index, a);  // the key written into the record, as an index is
    EXPECT_EQ(b.value.offset, 3U);
    EXPECT_EQ(b.value.size, 2U);

    auto again = urd::data<Blob> { urd::Sequence<int, urd::flat> { 1, 2, 3 } };
    EXPECT_EQ(urd::insert_at(store, urd::key<>(), again), std::make_pair(a, false));  // stored once
    EXPECT_EQ(urd::find_at(store, urd::key<>(), again), a);
    EXPECT_TRUE(urd::find_at(store, urd::key<>(), urd::data<Blob> { urd::Sequence<int, urd::flat> { 9 } }).is_none());

    EXPECT_TRUE(std::ranges::equal(urd::record_at(store, b).values, std::vector<int> { 4, 5 }));
    EXPECT_TRUE(std::ranges::equal(urd::stored_field<&urd::data<Blob>::values, BlobRef>::read(urd::record_at(store, b)), std::vector<int> { 4, 5 }));
    EXPECT_TRUE(urd::contains_key(store, a));
    EXPECT_FALSE(urd::contains_key(store, urd::key<Blob>()));  // none
    EXPECT_FALSE(urd::contains_key(store, urd::key<Blob>(BlobHandle { 0, 2 })));

    EXPECT_EQ(urd::Hash<urd::key<Blob>> {}(a), urd::Hash<urd::key<Blob>> {}(again.index));  // hashed by its handle
    EXPECT_NE(a, b);
}

namespace
{
/// A key of three parts: shelves (by relation) of blocks (by block) of items.
struct KeyBlock
{
};
}  // namespace

using NestBlocks = urd::Map<urd::index<KeyBlock>, NestItems, urd::dense, urd::layered>;
using NestShelves = urd::Map<urd::index<KeyRelation>, NestBlocks, urd::dense, urd::layered>;
static_assert(urd::SelectsForInsertBy<NestShelves, KeyRelation> && urd::InsertsRecordsOf<NestItems, NestItem>);

TEST(Key, ARecordIsInsertedUnderTheKnownPartsOfItsKey)
{
    auto record_5 = urd::data<NestItem> { 5 };
    auto record_8 = urd::data<NestItem> { 8 };
    auto record_21 = urd::data<NestItem> { 21 };
    using ShelfKey = urd::key<KeyRelation, KeyBlock, NestItem>;
    const auto known = urd::key<KeyRelation, KeyBlock>(urd::index<KeyRelation>(1), urd::index<KeyBlock>(4));
    auto shelves = NestShelves();
    const auto [first, inserted] = urd::insert_at(shelves, known, record_5);  // each level made on demand
    static_assert(std::same_as<std::remove_const_t<decltype(first)>, ShelfKey>);
    EXPECT_TRUE(inserted);
    EXPECT_EQ(first.get<NestItem>(), urd::index<NestItem>(0));
    EXPECT_EQ(urd::insert_at(shelves, known, record_5), std::pair(first, false));  // deduplicated
    const auto second = urd::insert_at(shelves, known, record_8).first;
    EXPECT_EQ(record_8.index, second.get<NestItem>());  // the record holds its whole key: its last part written in
    EXPECT_EQ(second.get<NestItem>(), urd::index<NestItem>(1));
    EXPECT_EQ(urd::record_at(shelves, second)->weight, 8);  // read back by the same fold
    EXPECT_EQ(urd::find_at(shelves, known, record_8), second);
    static_assert(std::same_as<urd::key<>, decltype(urd::built_key<>(record_8))>);  // a key of one part is known by nothing
    EXPECT_TRUE(urd::find_at(shelves, known, urd::data<NestItem> { 13 }).is_none());
    EXPECT_TRUE(urd::find_at(shelves, urd::key<KeyRelation, KeyBlock>(urd::index<KeyRelation>(1), urd::index<KeyBlock>(5)), urd::data<NestItem> { 5 })
                    .is_none());  // no block 5

    // Over a parent: its records found, its numbering continued in the child's own levels, built over the parent's.
    auto child = NestShelves();
    child.layer_over(&shelves);
    EXPECT_EQ(urd::find_at(child, known, urd::data<NestItem> { 8 }), second);
    EXPECT_EQ(urd::insert_at(child, known, record_5), std::pair(first, false));
    const auto third = urd::insert_at(child, known, record_21).first;
    EXPECT_EQ(third.get<NestItem>(), urd::index<NestItem>(2));
    EXPECT_EQ(urd::record_at(child, third)->weight, 21);
    EXPECT_EQ(&*urd::record_at(child, second), &*urd::record_at(shelves, second));    // the parent's record, in place
    EXPECT_TRUE(urd::find_at(shelves, known, urd::data<NestItem> { 21 }).is_none());  // the parent knows nothing of it
}

TEST(Key, StoredFlatPartByPart)
{
    auto records = Pool<Keyed, urd::flat>(urd::layer { 0 });
    auto record = Keyed { urd::flat_string(std::string_view("at")), RowKey(urd::index<KeyRelation>(3), urd::index<KeyRow>(4)) };
    const auto [at, inserted] = records.insert(record);
    EXPECT_TRUE(inserted);
    EXPECT_EQ(records[at].row, record.row);
    EXPECT_EQ(records.insert(record), std::pair(at, false));
}

TEST(Layered, RowPoolsContinueTheirParent)
{
    using Row = Sequence<int, urd::frozen>;
    using RowIndex = urd::index<Row>;
    using Rows = Pool<Row, urd::monotone, urd::layered>;
    auto parent = Rows();
    const auto first = parent.insert({ 1, 2, 3 }).first;
    const auto second = parent.insert({ 4 }).first;
    auto child = Rows();
    child.layer_over(&parent);
    EXPECT_EQ(child.base(), 2U);
    EXPECT_EQ(child.insert({ 1, 2, 3 }), std::pair(first, false));  // the parent's row, found through the chain
    const auto third = child.insert({ 5, 6 }).first;
    EXPECT_EQ(third, RowIndex(2));
    const auto expected_first = Row { 1, 2, 3 };
    const auto expected_third = Row { 5, 6 };
    EXPECT_EQ(child.get(first), expected_first);
    EXPECT_EQ(child.get(third), expected_third);
    EXPECT_EQ(child.row_size(second), 1U);
    EXPECT_EQ(child.at(first).size(), 3U);
    const auto writes = std::vector<urd::Write<int>> { { 1, 9 } };
    const auto written = child.insert(first, std::span<const urd::Write<int>>(writes)).first;
    EXPECT_EQ(written, RowIndex(3));
    const auto expected_written = Row { 1, 9, 3 };
    EXPECT_EQ(child.get(written), expected_written);
    EXPECT_EQ(parent.insert({ 1, 9, 3 }).first, RowIndex(2));  // the parent knows nothing of it
    EXPECT_TRUE((urd::testing::inspect::parent(child) != nullptr && urd::testing::inspect::parent(child)->size() > child.base()));
    EXPECT_THROW((void) child.insert({ 7, 7 }), std::logic_error);  // its new indices would collide with the parent's
    EXPECT_EQ(urd::testing::inspect::parent(child), &parent);
}

TEST(Layered, AnExclusiveInsertNumbersAndFindsRowsAsAShared)
{
    using Row = Sequence<unsigned, urd::frozen>;
    using Rows = Pool<Row, urd::monotone, urd::layered, urd::concurrent>;
    const auto prehash = [](const std::vector<unsigned>& row) { return urd::prehashed<std::vector<unsigned>> { row, urd::hash_range(row) }; };
    const auto rows = std::vector<std::vector<unsigned>> { { 1, 2, 3 }, { 4 }, { 5, 6 }, { 7, 8, 9, 10 } };
    auto parent = Rows();
    const auto inherited = parent.insert(prehash(rows[0])).first;
    auto shared = Rows();
    shared.layer_over(&parent);
    auto exclusive = Rows();
    exclusive.layer_over(&parent);

    // The parent's row is found in the parent, a frozen layer, without being stored again.
    EXPECT_EQ(exclusive.insert(prehash(rows[0]), urd::exclusive_write), std::pair(inherited, false));
    for (std::size_t each = 1; each < rows.size(); ++each)
    {
        const auto [shared_at, shared_stored] = shared.insert(prehash(rows[each]));
        const auto [exclusive_at, exclusive_stored] = exclusive.insert(prehash(rows[each]), urd::exclusive_write);
        EXPECT_TRUE(shared_stored);
        EXPECT_TRUE(exclusive_stored);
        EXPECT_EQ(exclusive_at, shared_at);
    }
    // What it stored alone, an exclusive insert and a shared lookup find again.
    for (std::size_t each = 1; each < rows.size(); ++each)
    {
        const auto at = exclusive.find(prehash(rows[each]));
        EXPECT_EQ(exclusive.insert(prehash(rows[each]), urd::exclusive_write), std::pair(at, false));
        EXPECT_EQ(exclusive.insert(prehash(rows[each])), std::pair(at, false));
    }
    EXPECT_EQ(exclusive.size(), shared.size());
}

TEST(Layered, ViewsPointAtTheOwningLayer)
{
    using Points = Pool<Point, urd::flat, urd::layered>;
    using PointView = urd::index_view<Point, Points>;
    auto root = Points(urd::layer { 0 });
    const auto one = root.insert(Point(1)).first;
    auto child = Points(urd::layer { 1 });
    child.layer_over(&root);
    const auto two = child.insert(Point(2)).first;
    EXPECT_EQ(child.insert(Point(1)).first, one);
    EXPECT_EQ(&child.owner(one), &root);
    EXPECT_EQ(&child.owner(two), &child);
    const auto equal = urd::EqualTo<PointView> {};
    EXPECT_TRUE(equal(child.view(one), root.view(one)));  // the same element, whichever layer it was asked of
    EXPECT_EQ(urd::Hash<PointView> {}(child.view(one)), urd::Hash<PointView> {}(root.view(one)));
    EXPECT_FALSE(equal(child.view(two), root.view(one)));
    EXPECT_EQ(child.view(one).member<&Point::x>(), 1);
    EXPECT_EQ(child.view(two).context().layer(), 1U);
    EXPECT_EQ(child.view(one).context().layer(), 0U);
    EXPECT_FALSE(child.contains(urd::index<Point>(2)));
    child.clear();
    EXPECT_EQ(child.size(), 1U);
    EXPECT_FALSE(child.contains(Point(2)));
    EXPECT_TRUE(child.contains(Point(1)));
}

// A pool names the handle it hands out (urd::pool<V, H>): a pool of urd::data<T>, the record a Store holds for an
// index<T>, hands out index<T>, and its views are of T; layered too, its indices continuing the parent's.
namespace
{
struct Symbol
{
    using storage = urd::interned;
};
}  // namespace

template<>
struct urd::data<Symbol>
{
    int id = 0;

    data() = default;

    explicit data(int id_) : id(id_) {}

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    using fields = urd::Fields<urd::field<"id", &data::id>>;
};

template<typename V>
struct urd::view_mixin<Symbol, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] auto id() const noexcept { return member<&record_of<V>::id>(*this); }
};

namespace
{
using SymbolIndex = urd::index<Symbol>;
using Symbols = Store<pool<urd::data<Symbol>, SymbolIndex>, urd::flat>;
using LayeredSymbols = Store<pool<urd::data<Symbol>, SymbolIndex>, urd::flat, urd::stable_refs, urd::layered>;
static_assert(std::same_as<Symbols::handle_type, SymbolIndex>);
static_assert(std::same_as<Symbols::representation, urd::repr::Numbered<urd::repr::RecordInterner<urd::data<Symbol>, false, false, SymbolIndex>>>);
static_assert(std::same_as<LayeredSymbols::handle_type, SymbolIndex>);
// The default is unchanged: a pool of V hands out index<V>.
static_assert(std::same_as<Pool<Point, urd::flat>::handle_type, urd::index<Point>>);
}  // namespace

TEST(Pools, NameTheHandleTheyHandOut)
{
    auto symbols = Symbols(urd::layer { 0 });
    const auto [a, inserted] = symbols.insert(urd::data<Symbol> { 7 });
    static_assert(std::same_as<std::remove_const_t<decltype(a)>, SymbolIndex>);
    EXPECT_TRUE(inserted);
    EXPECT_EQ(symbols.find(urd::data<Symbol> { 7 }), a);
    EXPECT_EQ(symbols[a].id, 7);
    static_assert(std::same_as<decltype(symbols.view(a)), urd::index_view<Symbol, Symbols>>);
    EXPECT_EQ(symbols.view(a).index(), a);

    auto root = LayeredSymbols(urd::layer { 0 });
    const auto one = root.insert(urd::data<Symbol> { 1 }).first;
    auto child = LayeredSymbols(urd::layer { 1 });
    child.layer_over(&root);
    const auto two = child.insert(urd::data<Symbol> { 2 }).first;
    EXPECT_EQ(child.insert(urd::data<Symbol> { 1 }).first, one);
    EXPECT_EQ(two, SymbolIndex(1));
    EXPECT_EQ(child[two].id, 2);
    EXPECT_EQ(child[one].id, 1);
    EXPECT_EQ(&child.owner(one), &root);
}

namespace
{
using IndexedRows = Pool<Sequence<int, urd::frozen>, urd::multi_indexed>;
using IndexedColumns = Pool<Sequence<std::uint32_t, urd::frozen>, urd::by_column_widths, urd::multi_indexed>;
static_assert(std::same_as<IndexedRows::representation, urd::repr::MultiIndexPool<Pool<Sequence<int, urd::frozen>>::representation>>);
static_assert(iterable<IndexedRows> && erasable<IndexedRows> && erasable<IndexedColumns>);

/// The handles of the rows of `rows` whose `columns` hold `key`, by brute force, sorted.
template<typename P>
std::vector<typename P::handle_type>
matching(const P& rows, const std::vector<std::size_t>& columns, const std::vector<typename P::value_type::value_type>& key)
{
    auto result = std::vector<typename P::handle_type>();
    for (const auto handle : rows)
    {
        const auto row = rows.get(handle);
        if (std::ranges::equal(columns | std::views::transform([&](std::size_t c) { return row[c]; }), key))
            result.push_back(handle);
    }
    return result;
}

template<typename P>
std::vector<typename P::handle_type> sorted(std::pair<typename P::const_iterator, typename P::const_iterator> range)
{
    auto result = std::vector<typename P::handle_type>(range.first, range.second);
    std::ranges::sort(result);
    return result;
}

/// Random inserts and erases, with indexes added before and in between; every index answers as a scan does.
template<typename P>
void check_indexes(P rows)
{
    using E = typename P::value_type::value_type;
    auto random = std::mt19937(7);  // NOLINT(cert-msc32-c,cert-msc51-cpp): a fixed seed, for a reproducible test
    const auto columns = std::vector<std::vector<std::size_t>> { { 0 }, { 2, 0 }, {}, { 1, 2 } };
    auto numbers = std::vector<std::size_t>();
    numbers.push_back(rows.add_index(columns[0]));
    numbers.push_back(rows.add_index(columns[1]));
    EXPECT_EQ(rows.add_index(columns[0]), numbers[0]);  // the same columns: the same index
    for (int step = 0; step < 2000; ++step)
    {
        if (step == 500)
        {
            numbers.push_back(rows.add_index(columns[2]));
            numbers.push_back(rows.add_index(columns[3]));
        }
        if (step == 1500)
            rows.clear();
        const auto row = std::vector<E> { E(random() % 5), E(random() % 3), E(random() % 4) };
        if (random() % 3 == 0 && !rows.empty())
            rows.erase(typename P::handle_type(static_cast<std::uint32_t>(random() % rows.size())));
        else
            rows.insert(row);
        for (std::size_t i = 0; i < numbers.size(); ++i)
        {
            auto key = std::vector<E>();
            for (const auto c : columns[i])
                key.push_back(row[c]);
            const auto index = rows.index(numbers[i]);
            const auto expected = matching(rows, columns[i], key);
            ASSERT_EQ(index.count(key), expected.size());
            ASSERT_EQ(index.contains(key), !expected.empty());
            ASSERT_EQ(sorted<P>(index.equal_range(key)), expected);
        }
    }
}
}  // namespace

// A multi-index pool keeps its indexes as rows come and go, the last row moving into an erased one's handle.
TEST(MultiIndexed, IndexesAnswerAsAScan)
{
    check_indexes(IndexedRows());
    check_indexes(IndexedColumns(urd::column_widths(3, 8)));
}

TEST(MultiIndexed, IteratesItsHandles)
{
    auto rows = IndexedRows();
    const auto a = rows.insert({ 1, 2 }).first;
    const auto b = rows.insert({ 1, 3 }).first;
    EXPECT_EQ(std::vector(rows.begin(), rows.end()), (std::vector { a, b }));
    const auto by_first = rows.add_index(std::vector<std::size_t> { 0 });
    EXPECT_EQ(rows.index(by_first).count(std::vector { 1 }), 2U);
    rows.erase(a);  // b moves into a's handle
    EXPECT_EQ(std::vector(rows.begin(), rows.end()), std::vector { a });
    EXPECT_EQ(*rows.index(by_first).find(std::vector { 1 }), a);
    EXPECT_EQ(rows.index(by_first).find(std::vector { 2 }), rows.index(by_first).end());
}
