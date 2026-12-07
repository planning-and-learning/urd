// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "urd/elements/canonical.hpp"

#include "urd/elements/concepts.hpp"
#include "urd/elements/data.hpp"
#include "urd/elements/index.hpp"
#include "urd/repr/sequences/flat_sequence.hpp"
#include "urd/store.hpp"

#include <cstdint>
#include <gtest/gtest.h>
#include <type_traits>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/view.hpp>
#include <urd/tags.hpp>
#include <utility>
#include <vector>

namespace urd::tests
{
namespace
{
struct CanonicalizationTestTag
{
    using storage = urd::interned;
};
}  // namespace

using Tag = CanonicalizationTestTag;
}  // namespace urd::tests

template<>
struct urd::data<urd::tests::CanonicalizationTestTag>
{
    std::uint32_t value {};

    data() = default;

    explicit data(std::uint32_t value_) : value(value_) {}

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"value", &data::value>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }
};

namespace urd::tests
{
namespace
{
struct CanonicalizationSetsTag
{
    using storage = urd::interned;
};
}  // namespace
}  // namespace urd::tests

/// A record that holds one list as a set, one as a bag, and one in the order it was given.
template<>
struct urd::data<urd::tests::CanonicalizationSetsTag>
{
    urd::Store<urd::sequence<std::uint32_t>, urd::flat> set;
    urd::Store<urd::sequence<std::uint32_t>, urd::flat> bag;
    urd::Store<urd::sequence<std::uint32_t>, urd::flat> order;

    data() = default;

    data(urd::Store<urd::sequence<std::uint32_t>, urd::flat> set_,
         urd::Store<urd::sequence<std::uint32_t>, urd::flat> bag_,
         urd::Store<urd::sequence<std::uint32_t>, urd::flat> order_) :
        set(std::move(set_)),
        bag(std::move(bag_)),
        order(std::move(order_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::
            Fields<urd::field<"set", &data::set, urd::sorted, urd::unique>, urd::field<"bag", &data::bag, urd::sorted>, urd::field<"order", &data::order>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }
};

namespace urd::tests
{
namespace
{
struct CanonicalizationNestedTag
{
    using storage = urd::interned;
};
}  // namespace
}  // namespace urd::tests

/// A record that holds a record of sets in place.
template<>
struct urd::data<urd::tests::CanonicalizationNestedTag>
{
    urd::data<urd::tests::CanonicalizationSetsTag> inner;

    data() = default;

    explicit data(urd::data<urd::tests::CanonicalizationSetsTag> inner_) : inner(std::move(inner_)) {}

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"inner", &data::inner>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }
};

template<typename V>
struct urd::view_mixin<urd::tests::CanonicalizationTestTag, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) value() const { return self().template member<&urd::record_of<V>::value>(); }
};

namespace urd::tests
{

TEST(UrdCanonical, CommonCanonicalizeIndexListSortsAndDeduplicates)
{
    auto list = urd::Store<urd::sequence<urd::index<Tag>>, urd::flat> {};
    list.push_back(urd::index<Tag>(2));
    list.push_back(urd::index<Tag>(1));
    list.push_back(urd::index<Tag>(2));
    list.push_back(urd::index<Tag>(3));

    EXPECT_FALSE(urd::is_canonical(list));
    EXPECT_FALSE(urd::is_canonical<false>(list));

    urd::canonicalize<false>(list);

    ASSERT_EQ(list.size(), 4);
    EXPECT_FALSE(urd::is_canonical(list));
    EXPECT_TRUE(urd::is_canonical<false>(list));
    EXPECT_EQ(list[0].value, 1);
    EXPECT_EQ(list[1].value, 2);
    EXPECT_EQ(list[2].value, 2);
    EXPECT_EQ(list[3].value, 3);

    urd::canonicalize(list);

    ASSERT_EQ(list.size(), 3);
    EXPECT_TRUE(urd::is_canonical(list));
    EXPECT_EQ(list[0].value, 1);
    EXPECT_EQ(list[1].value, 2);
    EXPECT_EQ(list[2].value, 3);
}

TEST(UrdCanonical, CommonCanonicalizeRecordListSortsAndDeduplicates)
{
    auto list = urd::Store<urd::sequence<urd::data<Tag>>, urd::flat> {};
    list.push_back(urd::data<Tag>(3));
    list.push_back(urd::data<Tag>(1));
    list.push_back(urd::data<Tag>(3));
    list.push_back(urd::data<Tag>(2));

    EXPECT_FALSE(urd::is_canonical(list));
    EXPECT_FALSE(urd::is_canonical<false>(list));

    urd::canonicalize<false>(list);

    ASSERT_EQ(list.size(), 4);
    EXPECT_FALSE(urd::is_canonical(list));
    EXPECT_TRUE(urd::is_canonical<false>(list));
    EXPECT_EQ(list[0].value, 1);
    EXPECT_EQ(list[1].value, 2);
    EXPECT_EQ(list[2].value, 3);
    EXPECT_EQ(list[3].value, 3);

    urd::canonicalize(list);

    ASSERT_EQ(list.size(), 3);
    EXPECT_TRUE(urd::is_canonical(list));
    EXPECT_EQ(list[0].value, 1);
    EXPECT_EQ(list[1].value, 2);
    EXPECT_EQ(list[2].value, 3);
}

TEST(UrdCanonical, CommonCanonicalizeOptionalIsNoOp)
{
    auto value = urd::flat_optional<int> { 4 };

    EXPECT_TRUE(urd::is_canonical(value));
    urd::canonicalize(value);

    ASSERT_TRUE(value.has_value());
    EXPECT_EQ(*value, 4);
}

TEST(UrdCanonical, ARecordIsCanonicalizedAsItsFieldsPromise)
{
    auto record = urd::data<CanonicalizationSetsTag> {};
    for (const auto value : { 3U, 1U, 3U, 2U })
    {
        record.set.push_back(value);
        record.bag.push_back(value);
        record.order.push_back(value);
    }
    EXPECT_FALSE(urd::is_canonical(record));

    urd::canonicalize(record);

    EXPECT_TRUE(urd::is_canonical(record));
    EXPECT_EQ(std::vector<std::uint32_t>(record.set.begin(), record.set.end()), (std::vector<std::uint32_t> { 1, 2, 3 }));         // sorted, unique
    EXPECT_EQ(std::vector<std::uint32_t>(record.bag.begin(), record.bag.end()), (std::vector<std::uint32_t> { 1, 2, 3, 3 }));      // sorted
    EXPECT_EQ(std::vector<std::uint32_t>(record.order.begin(), record.order.end()), (std::vector<std::uint32_t> { 3, 1, 3, 2 }));  // as given
}

TEST(UrdCanonical, ARecordHeldInPlaceIsCanonicalizedWithItsHolder)
{
    auto record = urd::data<CanonicalizationNestedTag> {};
    for (const auto value : { 3U, 1U, 3U })
        record.inner.set.push_back(value);
    EXPECT_FALSE(urd::is_canonical(record));

    urd::canonicalize(record);

    EXPECT_TRUE(urd::is_canonical(record));
    EXPECT_EQ(std::vector<std::uint32_t>(record.inner.set.begin(), record.inner.set.end()), (std::vector<std::uint32_t> { 1, 3 }));
}

}  // namespace urd::tests
