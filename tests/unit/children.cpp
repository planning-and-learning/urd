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
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <vector>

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

struct Tree
{
};
}  // namespace

// Its own handle (its index) is no field: the walks read its fields only.
template<>
struct urd::data<Tree>
{
    urd::key<Tree> index;
    LeafIndex single;
    urd::Store<urd::sequence<urd::Store<urd::sequence<LeafIndex>, urd::flat>>, urd::flat> matrix;
    urd::Store<urd::sequence<urd::flat_variant<LeafIndex, int>>, urd::flat> variants;
    urd::Store<urd::sequence<Pair>, urd::flat> pairs;
    urd::Store<urd::sequence<urd::flat_variant<LeafIndex, urd::index<Tree>>>, urd::flat> operands;
    urd::flat_optional<LeafIndex> present;
    urd::flat_optional<LeafIndex> absent;
    urd::flat_pair<LeafIndex, urd::index<Tree>> link;
    int unrelated = 0;

    data() = default;

    data(LeafIndex single_,
         urd::Store<urd::sequence<urd::Store<urd::sequence<LeafIndex>, urd::flat>>, urd::flat> matrix_,
         urd::Store<urd::sequence<urd::flat_variant<LeafIndex, int>>, urd::flat> variants_,
         urd::Store<urd::sequence<Pair>, urd::flat> pairs_,
         urd::Store<urd::sequence<urd::flat_variant<LeafIndex, urd::index<Tree>>>, urd::flat> operands_,
         urd::flat_optional<LeafIndex> present_,
         urd::flat_optional<LeafIndex> absent_,
         urd::flat_pair<LeafIndex, urd::index<Tree>> link_,
         int unrelated_) :
        index(),
        single(single_),
        matrix(std::move(matrix_)),
        variants(std::move(variants_)),
        pairs(std::move(pairs_)),
        operands(std::move(operands_)),
        present(std::move(present_)),
        absent(std::move(absent_)),
        link(link_),
        unrelated(unrelated_)
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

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

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<Tree> key() const noexcept { return urd::key<Tree>(index); }
};

template<typename V>
struct urd::view_mixin<Tree, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) single() const noexcept { return self().template member<&urd::record_of<V>::single>(); }

    [[nodiscard]] decltype(auto) matrix() const noexcept { return self().template member<&urd::record_of<V>::matrix>(); }

    [[nodiscard]] decltype(auto) variants() const noexcept { return self().template member<&urd::record_of<V>::variants>(); }

    [[nodiscard]] decltype(auto) pairs() const noexcept { return self().template member<&urd::record_of<V>::pairs>(); }

    [[nodiscard]] decltype(auto) operands() const noexcept { return self().template member<&urd::record_of<V>::operands>(); }

    [[nodiscard]] decltype(auto) present() const noexcept { return self().template member<&urd::record_of<V>::present>(); }

    [[nodiscard]] decltype(auto) absent() const noexcept { return self().template member<&urd::record_of<V>::absent>(); }

    [[nodiscard]] decltype(auto) link() const noexcept { return self().template member<&urd::record_of<V>::link>(); }

    [[nodiscard]] decltype(auto) unrelated() const noexcept { return self().template member<&urd::record_of<V>::unrelated>(); }
};

namespace
{

struct Context
{
    template<typename T>
    [[nodiscard]] urd::index_view<T, Context> view(urd::index<T> at) const
    { return { at, this }; }
};

// A nested index<Tree> is a child, Tree's own handle (no field of it) is not.

/// A context that holds nodes itself and reads leaves through another (a repository it nests): its views of leaves are
/// read through that one.
struct Nested
{
    Context leaves;

    [[nodiscard]] urd::index_view<Tree, Nested> view(urd::index<Tree> at) const { return { at, this }; }

    [[nodiscard]] urd::index_view<Leaf, Context> view(LeafIndex at) const { return leaves.view(at); }
};

urd::data<Tree> make_node()
{
    auto node = urd::data<Tree>();
    node.index = urd::index<Tree>(0);
    node.single = LeafIndex(1);
    node.matrix.emplace_back();
    node.matrix[0].push_back(LeafIndex(2));
    node.matrix[0].push_back(LeafIndex(3));
    node.variants.push_back(LeafIndex(4));
    node.variants.push_back(7);
    node.pairs.push_back(Pair { LeafIndex(5), LeafIndex(6) });
    node.operands.push_back(LeafIndex(10));
    node.operands.push_back(urd::index<Tree>(11));
    node.present = LeafIndex(12);
    node.link = { LeafIndex(13), urd::index<Tree>(14) };
    node.unrelated = 9;
    return node;
}

TEST(Children, VisitsEveryNestedShapeInMemberOrder)
{
    const auto context = Context();
    auto visited = std::vector<LeafIndex::value_type>();
    auto nodes = std::vector<LeafIndex::value_type>();
    urd::for_each_child<Tree>(make_node(),
                              context,
                              [&]<typename U>(urd::index_view<U, Context> child)
                              {
                                  visited.push_back(child.index().value);
                                  if constexpr (std::same_as<U, Tree>)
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
    urd::for_each_child<Tree>(make_node(), nested, [&](urd::index_view<Tree, Nested> child) { visited.push_back(child.index().value); });
    EXPECT_EQ(visited, (std::vector<LeafIndex::value_type> { 11, 14 }));
}

// The view overload visits the children of the record the view reads, through the view's own context.
TEST(Children, VisitsTheChildrenOfAView)
{
    const auto context = Context();
    const auto node = make_node();
    const auto view = urd::borrowed_view<Tree, Context, urd::data<Tree>>(&node, &context);
    auto visited = std::vector<LeafIndex::value_type>();
    urd::for_each_child<Tree>(view, [&]<typename U>(urd::index_view<U, Context> child) { visited.push_back(child.index().value); });
    EXPECT_EQ(visited, (std::vector<LeafIndex::value_type> { 1, 2, 3, 4, 5, 6, 10, 11, 12, 13, 14 }));
}

TEST(Children, MapsEveryNestedShapeAndKeepsTheRest)
{
    const auto context = Context();
    const auto source = make_node();
    auto scratch = urd::data<Tree>();  // a checked-out builder in the libraries: its memory is reused
    const auto& mapped = urd::map_children<Tree>(source,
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
    EXPECT_EQ(cista::get<urd::index<Tree>>(mapped.operands[1]).value, 111U);
    EXPECT_EQ(mapped.present->value, 112U);
    EXPECT_FALSE(mapped.absent.has_value());
    EXPECT_EQ(mapped.link.first.value, 113U);
    EXPECT_EQ(mapped.link.second.value, 114U);
    EXPECT_EQ(mapped.unrelated, 9);
    // The scratch's own handle is kept (none: the mapped record is a new one, given its index when interned), and the
    // source is left as it was.
    EXPECT_TRUE(mapped.index.is_none());
    EXPECT_EQ(source.single.value, 1U);
}

TEST(Children, MapsChildrenThroughViewsToo)
{
    const auto context = Context();
    const auto source = make_node();
    auto scratch = urd::data<Tree>();  // a checked-out builder in the libraries: its memory is reused
    const auto& mapped = urd::map_children<Tree>(source, scratch, context, [](auto child) { return child; });
    EXPECT_EQ(mapped.single.value, 1U);
    EXPECT_EQ(cista::get<urd::index<Tree>>(mapped.operands[1]).value, 11U);
}

using Operand = std::variant<urd::index_view<Leaf, Context>, urd::index_view<Tree, Context>>;

// Each variant slot (outside another variant) is handed to the callback whole, resolved, and may become another
// alternative; the children outside variants are mapped as map_children maps them; the scratch's own handle is kept.
TEST(Children, MapsWholeVariantSlots)
{
    const auto context = Context();
    const auto source = make_node();
    auto scratch = urd::data<Tree>();  // a checked-out builder in the libraries: its memory is reused
    auto slots = std::vector<std::size_t>();
    const auto& mapped =
        urd::map_variant_children<Tree>(source,
                                        scratch,
                                        context,
                                        [&]<typename A>(const A& child)
                                        {
                                            if constexpr (std::same_as<A, Operand>)
                                            {
                                                slots.push_back(child.index());
                                                // Every operand becomes a Tree.
                                                return std::visit([](auto operand) { return urd::index<Tree>(operand.index().value + 200); }, child);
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
    EXPECT_TRUE(mapped.index.is_none());
    EXPECT_EQ(cista::get<LeafIndex>(mapped.variants[0]).value, 4U);
    EXPECT_EQ(cista::get<int>(mapped.variants[1]), 7);
    EXPECT_EQ(cista::get<urd::index<Tree>>(mapped.operands[0]).value, 210U);
    EXPECT_EQ(cista::get<urd::index<Tree>>(mapped.operands[1]).value, 211U);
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
