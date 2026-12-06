// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// urd::for_each_child and urd::map_children: the child indices of a record, in every nested shape of its cista members,
// as the views their context makes.

#include "urd/elements/children.hpp"

#include "urd/elements/view.hpp"

#include <boost/mp11/list.hpp>
#include <cista/containers/optional.h>
#include <cista/containers/pair.h>
#include <cista/containers/variant.h>
#include <concepts>
#include <gtest/gtest.h>
#include <variant>
#include <vector>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace
{

struct Leaf
{
};

using LeafIndex = urd::index<Leaf>;

struct Pair
{
    LeafIndex first;
    LeafIndex second;

    static constexpr auto cista_members() noexcept { return urd::Members<&Pair::first, &Pair::second> {}; }
};

struct Node
{
};
}  // namespace

// Its own handle (self) is no field: the walks read its fields only.
template<>
struct urd::data<Node>
{
    urd::index<Node> self;
    LeafIndex single;
    urd::Store<urd::sequence<urd::Store<urd::sequence<LeafIndex>, urd::flat>>, urd::flat> matrix;
    urd::Store<urd::sequence<urd::flat_variant<LeafIndex, int>>, urd::flat> variants;
    urd::Store<urd::sequence<Pair>, urd::flat> pairs;
    urd::Store<urd::sequence<urd::flat_variant<LeafIndex, urd::index<Node>>>, urd::flat> operands;
    urd::flat_optional<LeafIndex> present;
    urd::flat_optional<LeafIndex> absent;
    urd::flat_pair<LeafIndex, urd::index<Node>> link;
    int unrelated = 0;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"single", &data::single>,
                           urd::field<"matrix", &data::matrix>,
                           urd::field<"variants", &data::variants>,
                           urd::field<"pairs", &data::pairs>,
                           urd::field<"operands", &data::operands>,
                           urd::field<"present", &data::present>,
                           urd::field<"absent", &data::absent>,
                           urd::field<"link", &data::link>,
                           urd::field<"unrelated", &data::unrelated>> {};
    }

    static constexpr auto cista_members() noexcept
    {
        return urd::Members<&data::self,
                            &data::single,
                            &data::matrix,
                            &data::variants,
                            &data::pairs,
                            &data::operands,
                            &data::present,
                            &data::absent,
                            &data::link,
                            &data::unrelated> {};
    }
};

namespace
{

struct Context
{
    template<typename T>
    [[nodiscard]] urd::index_view<T, Context> view(urd::index<T> at) const
    { return { at, this }; }
};

// A nested index<Node> is a child, Node's own handle (no field of it) is not.

/// A context that holds nodes itself and reads leaves through another (a repository it nests): its views of leaves are
/// read through that one.
struct Nested
{
    Context leaves;

    [[nodiscard]] urd::index_view<Node, Nested> view(urd::index<Node> at) const { return { at, this }; }

    [[nodiscard]] urd::index_view<Leaf, Context> view(LeafIndex at) const { return leaves.view(at); }
};

urd::data<Node> make_node()
{
    auto node = urd::data<Node>();
    node.self = urd::index<Node>(0);
    node.single = LeafIndex(1);
    node.matrix.emplace_back();
    node.matrix[0].push_back(LeafIndex(2));
    node.matrix[0].push_back(LeafIndex(3));
    node.variants.push_back(LeafIndex(4));
    node.variants.push_back(7);
    node.pairs.push_back(Pair { LeafIndex(5), LeafIndex(6) });
    node.operands.push_back(LeafIndex(10));
    node.operands.push_back(urd::index<Node>(11));
    node.present = LeafIndex(12);
    node.link = { LeafIndex(13), urd::index<Node>(14) };
    node.unrelated = 9;
    return node;
}

TEST(Children, VisitsEveryNestedShapeInMemberOrder)
{
    const auto context = Context();
    auto visited = std::vector<LeafIndex::value_type>();
    auto nodes = std::vector<LeafIndex::value_type>();
    urd::for_each_child<Node>(make_node(),
                                        context,
                                        [&]<typename U>(urd::index_view<U, Context> child)
                                        {
                                            visited.push_back(child.index().value);
                                            if constexpr (std::same_as<U, Node>)
                                                nodes.push_back(child.index().value);
                                        });
    EXPECT_EQ(visited, (std::vector<LeafIndex::value_type> { 1, 2, 3, 4, 5, 6, 10, 11, 12, 13, 14 }));
    EXPECT_EQ(nodes, (std::vector<LeafIndex::value_type> { 11, 14 }));
}

// The children of a walk are the keys of the kinds its context holds itself: a leaf, read through the context a nested
// one reads it through, is none.
TEST(Children, AreTheKeysOfTheKindsItsContextHoldsItself)
{
    const auto nested = Nested();
    auto visited = std::vector<LeafIndex::value_type>();
    urd::for_each_child<Node>(make_node(), nested, [&](urd::index_view<Node, Nested> child) { visited.push_back(child.index().value); });
    EXPECT_EQ(visited, (std::vector<LeafIndex::value_type> { 11, 14 }));
}

// The view overload visits the children of the record the view reads, through the view's own context.
TEST(Children, VisitsTheChildrenOfAView)
{
    const auto context = Context();
    const auto node = make_node();
    const auto view = urd::borrowed_view<Node, Context, urd::data<Node>>(&node, &context);
    auto visited = std::vector<LeafIndex::value_type>();
    urd::for_each_child<Node>(view, [&]<typename U>(urd::index_view<U, Context> child) { visited.push_back(child.index().value); });
    EXPECT_EQ(visited, (std::vector<LeafIndex::value_type> { 1, 2, 3, 4, 5, 6, 10, 11, 12, 13, 14 }));
}

TEST(Children, MapsEveryNestedShapeAndKeepsTheRest)
{
    const auto context = Context();
    const auto source = make_node();
    auto scratch = urd::data<Node>();  // a checked-out builder in the libraries: its memory is reused
    const auto& mapped =
        urd::map_children<Node>(source,
                                          scratch,
                                          context,
                                          []<typename U>(urd::index_view<U, Context> child) { return urd::index<U>(child.index().value + 100); });
    EXPECT_EQ(mapped.single.value, 101U);
    EXPECT_EQ(mapped.matrix[0][0].value, 102U);
    EXPECT_EQ(mapped.matrix[0][1].value, 103U);
    EXPECT_EQ(cista::get<LeafIndex>(mapped.variants[0]).value, 104U);
    EXPECT_EQ(cista::get<int>(mapped.variants[1]), 7);
    EXPECT_EQ(mapped.pairs[0].first.value, 105U);
    EXPECT_EQ(mapped.pairs[0].second.value, 106U);
    EXPECT_EQ(cista::get<LeafIndex>(mapped.operands[0]).value, 110U);
    EXPECT_EQ(cista::get<urd::index<Node>>(mapped.operands[1]).value, 111U);
    EXPECT_EQ(mapped.present->value, 112U);
    EXPECT_FALSE(mapped.absent.has_value());
    EXPECT_EQ(mapped.link.first.value, 113U);
    EXPECT_EQ(mapped.link.second.value, 114U);
    EXPECT_EQ(mapped.unrelated, 9);
    // The scratch's own handle is kept (none: the mapped record is a new one, given its index when interned), and the
    // source is left as it was.
    EXPECT_TRUE(mapped.self.is_none());
    EXPECT_EQ(source.single.value, 1U);
}

TEST(Children, MapsChildrenThroughViewsToo)
{
    const auto context = Context();
    const auto source = make_node();
    auto scratch = urd::data<Node>();  // a checked-out builder in the libraries: its memory is reused
    const auto& mapped = urd::map_children<Node>(source, scratch, context, [](auto child) { return child; });
    EXPECT_EQ(mapped.single.value, 1U);
    EXPECT_EQ(cista::get<urd::index<Node>>(mapped.operands[1]).value, 11U);
}

using Operand = std::variant<urd::index_view<Leaf, Context>, urd::index_view<Node, Context>>;

// Each variant slot (outside another variant) is handed to the callback whole, resolved, and may become another
// alternative; the children outside variants are mapped as map_children maps them; the scratch's own handle is kept.
TEST(Children, MapsWholeVariantSlots)
{
    const auto context = Context();
    const auto source = make_node();
    auto scratch = urd::data<Node>();  // a checked-out builder in the libraries: its memory is reused
    auto slots = std::vector<std::size_t>();
    const auto& mapped =
        urd::map_variant_children<Node>(source,
                                                  scratch,
                                                  context,
                                                  [&]<typename A>(const A& child)
                                                  {
                                                      if constexpr (std::same_as<A, Operand>)
                                                      {
                                                          slots.push_back(child.index());
                                                          // Every operand becomes a Node.
                                                          return std::visit([](auto operand) { return urd::index<Node>(operand.index().value + 200); }, child);
                                                      }
                                                      else if constexpr (urd::variant_value<A>)
                                                      {
                                                          slots.push_back(child.index());
                                                          return child;
                                                      }
                                                      else
                                                          return decltype(child.index())(child.index().value + 100);
                                                  });
    EXPECT_EQ(slots, (std::vector<std::size_t> { 0, 1, 0, 1 }));
    EXPECT_EQ(mapped.single.value, 101U);
    EXPECT_EQ(mapped.matrix[0][1].value, 103U);
    EXPECT_EQ(mapped.pairs[0].second.value, 106U);
    EXPECT_EQ(mapped.present->value, 112U);
    EXPECT_EQ(mapped.link.second.value, 114U);
    EXPECT_TRUE(mapped.self.is_none());
    EXPECT_EQ(cista::get<LeafIndex>(mapped.variants[0]).value, 4U);
    EXPECT_EQ(cista::get<int>(mapped.variants[1]), 7);
    EXPECT_EQ(cista::get<urd::index<Node>>(mapped.operands[0]).value, 210U);
    EXPECT_EQ(cista::get<urd::index<Node>>(mapped.operands[1]).value, 211U);
}

}  // namespace

// A member made only through its context (a packed storage, which only its pool opens): its builder's counterpart takes
// no assignment from it (urd::Assigns), so nothing that holds it is written from a record either.
namespace
{
struct Opened
{
};
}  // namespace

static_assert(urd::Assigns<int, int>);
static_assert(!urd::Assigns<int, Opened>);
static_assert(urd::Assigns<urd::Store<urd::sequence<int>>, urd::Store<urd::sequence<int>, urd::flat>>);
static_assert(!urd::Assigns<urd::Store<urd::sequence<int>>, urd::Store<urd::sequence<Opened>, urd::flat>>);
static_assert(!urd::Assigns<std::pair<int, int>, urd::flat_pair<int, Opened>>);
static_assert(!urd::Assigns<std::variant<int, int>, urd::flat_variant<int, Opened>>);
