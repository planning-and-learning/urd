// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// Builder-only kinds: a kind with a builder and no record (no data<T>, so no store, no index and no record views), as a
// search's nodes and plans are. It is pooled by urd::BuilderPools, a child of it is named by its tag and takes only the
// builder (urd::child), and it is cleared, filled, viewed, formatted, taken and cloned as any builder.

#include "urd/elements/builder_pools.hpp"
#include "urd/elements/builder_pools_impl.hpp"
#include "urd/elements/child.hpp"
#include "urd/elements/children.hpp"
#include "urd/elements/clone.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/flat_containers.hpp"
#include "urd/elements/view.hpp"
#include "urd/format.hpp"

#include <boost/mp11.hpp>
#include <concepts>
#include <fmt/format.h>
#include <gtest/gtest.h>
#include <string_view>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>

namespace
{
struct Part
{
    static constexpr std::string_view name = "Part";
    using storage = urd::builder_only;
};

struct Whole
{
    static constexpr std::string_view name = "Whole";
    using storage = urd::builder_only;
};

/// A context that stores nothing: the kinds read through it are builders only.
struct Parts
{
};
}  // namespace

template<>
struct urd::builder<Part, Parts>
{
    int weight {};

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"weight", &builder::weight>> {}; }
};

template<>
struct urd::builder<Whole, Parts>
{
    urd::child<Part, Parts> first;
    urd::Store<urd::sequence<urd::child<Part, Parts>>> rest;
    int count {};

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"first", &builder::first>, urd::field<"rest", &builder::rest>, urd::field<"count", &builder::count>> {}; }
};

template<typename V>
struct urd::view_mixin<Part, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) weight() const { return self().template member<&urd::record_of<V>::weight>(); }
};

template<typename V>
struct urd::view_mixin<Whole, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) first() const { return self().template member<&urd::record_of<V>::first>(); }

    [[nodiscard]] decltype(auto) rest() const { return self().template member<&urd::record_of<V>::rest>(); }

    [[nodiscard]] decltype(auto) count() const { return self().template member<&urd::record_of<V>::count>(); }
};

namespace
{
/// The pools of the two kinds, each before the kinds of its parts.
using Pools = urd::BuilderPools<Parts, boost::mp11::mp_list<Whole, Part>>;

using WholeView = urd::borrowed_view<Whole, Parts, urd::builder<Whole, Parts>>;

// A child of a kind of no record, named by its tag, holds a builder only: a variant of one alternative.
static_assert(std::same_as<urd::child<Part, Parts>::variant_type, std::variant<urd::built_child<Part, Parts>>>);
static_assert(!urd::RecordFields<Part> && !urd::RecordFields<Whole>);
static_assert(urd::ChecksOutBuilders<Pools, Part, Parts>);

/// The weight of a part child, read through its view.
int weight_of(const auto& child)
{
    return urd::visit_view(child, [](const auto& part) { return static_cast<int>(part.weight()); });
}
}  // namespace

TEST(BuilderOnly, IsPooledFilledAndViewedWithoutARecord)
{
    auto pools = Pools {};
    const auto parts = Parts {};
    auto whole = pools.checkout<Whole>();
    urd::builder_of(whole->first, pools).weight = 3;
    urd::builder_of(whole->rest.emplace_back(), pools).weight = 5;
    whole->count = 2;

    const auto view = WholeView(&*whole, &parts);
    EXPECT_EQ(weight_of(view.first()), 3);
    EXPECT_EQ(view.first().weight(), 3);  // a child read with its kind's getters, as its builder's view
    ASSERT_EQ(view.rest().size(), 1U);
    EXPECT_EQ(weight_of(view.rest()[0]), 5);
    EXPECT_EQ(view.count(), 2);
    // Formatted from its fields, a built child as the builder it is.
    EXPECT_EQ(fmt::format("{}", view),
              "Whole(\n    first=Part(\n        weight=3\n    )\n    rest=[\n        Part(\n            weight=5\n        )\n    ]\n    count=2\n)");
}

TEST(BuilderOnly, IsTakenAndClonedWithItsChildren)
{
    auto pools = Pools {};
    const auto parts = Parts {};
    auto whole = pools.checkout<Whole>();
    urd::builder_of(whole->first, pools).weight = 7;
    whole->count = 1;

    auto taken = std::exchange(*whole, {});
    EXPECT_EQ(whole->count, 0);  // left empty, fit to be filled again
    EXPECT_EQ(urd::built(taken.first).weight, 7);

    const auto copy = urd::clone(taken);
    EXPECT_EQ(urd::built(copy.first).weight, 7);
    EXPECT_NE(&urd::built(copy.first), &urd::built(taken.first));  // a slot of its own
    EXPECT_EQ(weight_of(WholeView(&copy, &parts).first()), 7);
}

TEST(BuilderOnly, ACheckedOutBuilderIsEmpty)
{
    auto pools = Pools {};
    {
        auto part = pools.checkout<Part>();
        part->weight = 9;
    }
    // Back in its pool, then checked out again: emptied, its buffers kept.
    EXPECT_EQ(pools.checkout<Part>()->weight, 0);
}

// A builder cloned into other pools (urd::clone(value, storage)) draws its children from them: it outlives the pools of
// its source, as a worker's result its caller keeps.
TEST(BuilderOnly, IsClonedIntoOtherPools)
{
    auto kept = Pools {};
    auto copy = kept.checkout<Whole>();
    {
        auto source = Pools {};
        auto whole = source.checkout<Whole>();
        urd::builder_of(whole->first, source).weight = 4;
        urd::builder_of(whole->rest.emplace_back(), source).weight = 6;
        whole->count = 1;
        *copy = urd::clone(*whole, kept);
    }  // the source's builders, then its pools, gone
    EXPECT_EQ(urd::built(copy->first).weight, 4);
    ASSERT_EQ(copy->rest.size(), 1U);
    EXPECT_EQ(urd::built(copy->rest[0]).weight, 6);
    EXPECT_EQ(copy->count, 1);
}

// A builder whose children are not filled yet (a built child starts empty: it has no other form) copies as one empty too.
TEST(BuilderOnly, AnEmptyBuilderIsCopied)
{
    const auto empty = urd::builder<Whole, Parts> {};
    const auto copy = urd::clone(empty);
    EXPECT_EQ(std::get<0>(copy.first), nullptr);  // its one form, built
    EXPECT_TRUE(copy.rest.empty());
    const auto constructed = urd::builder<Whole, Parts>(empty);  // a child's copy constructor clones it
    EXPECT_EQ(std::get<0>(constructed.first), nullptr);
}
