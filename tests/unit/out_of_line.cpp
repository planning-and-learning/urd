// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// Kinds kept out of line (urd::out_of_line): the builders of the listed kinds are written (with their views), compared
// and hashed by members declared in urd's headers and instantiated here, as a library's source would, and agree with
// those compiled in place; a kind not listed stays in place; one with a field fmt cannot write raises when written.

#include "urd/elements/out_of_line.hpp"

#include "urd/elements/builder_pools.hpp"
#include "urd/elements/builder_pools_impl.hpp"
#include "urd/elements/child.hpp"
#include "urd/elements/equal_to.hpp"
#include "urd/elements/handle.hpp"
#include "urd/elements/hash.hpp"
#include "urd/elements/view.hpp"
#include "urd/format.hpp"
#include "urd/out_of_line_instantiations.hpp"

#include <boost/mp11.hpp>
#include <fmt/format.h>
#include <gtest/gtest.h>
#include <stdexcept>
#include <string_view>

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

struct Sealed
{
    using storage = urd::builder_only;
};

/// A value fmt has no formatter for.
struct Opaque
{
    int bits {};

    friend bool operator==(const Opaque&, const Opaque&) = default;
};

/// A context whose library keeps Part and Sealed out of line, and Whole in place.
struct Kept
{
};
}  // namespace

template<>
struct urd::out_of_line<Kept>
{
    using kinds = boost::mp11::mp_list<Part, Sealed>;
};

template<>
struct urd::builder<Part, Kept>
{
    int weight {};

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"weight", &builder::weight>> {}; }
};

template<>
struct urd::builder<Whole, Kept>
{
    urd::child<Part, Kept> first;
    int count {};

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"first", &builder::first>, urd::field<"count", &builder::count>> {}; }
};

template<>
struct urd::builder<Sealed, Kept>
{
    Opaque secret {};

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"secret", &builder::secret>> {}; }
};

template<typename V>
struct urd::view_mixin<Sealed, V>
{
};

template<typename V>
struct urd::view_mixin<Part, V>
{
};

template<typename V>
struct urd::view_mixin<Whole, V>
{
};

URD_OUT_OF_LINE(Kept, 2)

namespace
{
using Pools = urd::BuilderPools<Kept, boost::mp11::mp_list<Whole, Part, Sealed>>;
using PartHandle = urd::handle<urd::builder<Part, Kept>>;

static_assert(urd::OutOfLine<Part, Kept> && !urd::OutOfLine<Whole, Kept>);
}  // namespace

TEST(OutOfLine, WritesAsInPlace)
{
    auto pools = Pools {};
    const auto kept = Kept {};
    auto whole = pools.checkout<Whole>();
    urd::builder_of(whole->first, pools).weight = 3;
    whole->count = 1;

    const auto part = urd::borrowed_view<Part, Kept, urd::builder<Part, Kept>>(&urd::built(whole->first), &kept);
    EXPECT_EQ(fmt::format("{}", urd::built(whole->first)), "Part(\n    weight=3\n)");
    EXPECT_EQ(fmt::format("{}", part), "Part(\n    weight=3\n)");
    EXPECT_EQ(fmt::format("{}", *whole), "Whole(\n    first=Part(\n        weight=3\n    )\n    count=1\n)");
}

TEST(OutOfLine, ComparesAndHashesHandlesAsTheirBuilders)
{
    auto pools = Pools {};
    const PartHandle one = pools.checkout<Part>();
    const PartHandle same = pools.checkout<Part>();
    const PartHandle other = pools.checkout<Part>();
    one->weight = 3;
    same->weight = 3;
    other->weight = 4;

    EXPECT_TRUE(urd::EqualTo<PartHandle> {}(one, same));
    EXPECT_FALSE(urd::EqualTo<PartHandle> {}(one, other));
    using PartHash = urd::Hash<urd::builder<Part, Kept>>;
    EXPECT_EQ(urd::Hash<PartHandle> {}(one), PartHash {}(*same));
}

TEST(OutOfLine, RaisesWritingAFieldWithNoFormatter)
{
    auto pools = Pools {};
    const auto kept = Kept {};
    const auto sealed = pools.checkout<Sealed>();
    const auto view = urd::borrowed_view<Sealed, Kept, urd::builder<Sealed, Kept>>(sealed.get(), &kept);

    EXPECT_THROW(static_cast<void>(fmt::format("{}", *sealed)), std::logic_error);
    EXPECT_THROW(static_cast<void>(fmt::format("{}", view)), std::logic_error);
}

// A builder that cannot be written still compares by its fields.
TEST(OutOfLine, ComparesABuilderItCannotWrite)
{
    auto pools = Pools {};
    using SealedHandle = urd::handle<urd::builder<Sealed, Kept>>;
    const SealedHandle one = pools.checkout<Sealed>();
    const SealedHandle same = pools.checkout<Sealed>();

    EXPECT_TRUE(urd::EqualTo<SealedHandle> {}(one, same));
}
