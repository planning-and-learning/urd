// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// A builder: its record's members in another memory organization (urd::builder, urd/elements/concepts.hpp). A node has a
// leaf and a list of leaves; its builder holds each as a child, interned (its index) or built (a builder of its own,
// held by its handle), and reads as the node does.
#include "urd/elements/child.hpp"
#include "urd/elements/children.hpp"
#include "urd/elements/clone.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/content.hpp"
#include "urd/elements/flat_containers.hpp"
#include "urd/elements/pack.hpp"
#include "urd/elements/view.hpp"
#include "urd/memory.hpp"
#include "urd/repr/maps/unordered_flat_map.hpp"
#include "urd/repr/sequences/flat_sequence.hpp"
#include "urd/repr/slots/slots.hpp"
#include "urd/store.hpp"
#include "urd/testing/allocations.hpp"

#include <concepts>
#include <cstdint>
#include <gtest/gtest.h>
#include <list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <urd/repr/sequences/sequence.hpp>
#include <utility>
#include <variant>
#include <vector>

// The forms a child of a stored record takes in these tests: its key and a builder of its own.

namespace
{
struct Leaf
{
    using storage = urd::interned;
};

struct Node
{
    using storage = urd::interned;
};
struct Nodes;

struct Tagged
{
    using storage = urd::interned;
};
struct Bin;
struct Placed;
struct Unplaced;

/// A key of its own for a leaf (as a row's is its pool and its id): its slot in Nodes.
struct LeafKey
{
    std::uint32_t slot = 0;

    friend bool operator==(const LeafKey&, const LeafKey&) = default;
};
}  // namespace

template<>
struct urd::data<Leaf>
{
    urd::key<Leaf> index;
    int weight = 0;

    data() = default;

    explicit data(int weight_) : index(), weight(weight_) {}

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"weight", &data::weight>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<Leaf> key() const noexcept { return urd::key<Leaf>(index); }
};

template<>
struct urd::data<Node>
{
    urd::key<Node> index;
    urd::index<Leaf> first;
    urd::Store<urd::sequence<urd::index<Leaf>>, urd::flat> rest;
    int depth = 0;

    data() = default;

    data(urd::index<Leaf> first_, urd::Store<urd::sequence<urd::index<Leaf>>, urd::flat> rest_, int depth_) :
        index(),
        first(first_),
        rest(std::move(rest_)),
        depth(depth_)
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"first", &data::first>, urd::field<"rest", &data::rest>, urd::field<"depth", &data::depth>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<Node> key() const noexcept { return urd::key<Node>(index); }
};

/// A record identified by its weight alone: its note is not what it is, as a state's derived atoms are not.
template<>
struct urd::data<Tagged>
{
    urd::key<Tagged> index;
    int weight = 0;
    int note = 0;

    data() = default;

    data(int weight_, int note_) : index(), weight(weight_), note(note_) {}

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"weight", &data::weight>, urd::field<"note", &data::note>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::Members<&data::weight> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<Tagged> key() const noexcept { return index; }
};

template<typename V>
struct urd::view_mixin<Tagged, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) weight() const noexcept { return self().template member<&urd::record_of<V>::weight>(); }

    [[nodiscard]] decltype(auto) note() const noexcept { return self().template member<&urd::record_of<V>::note>(); }
};

/// A record numbered within its bin (as a row within its relation: key<Bin, Placed>), identified by its weight alone: its
/// bin, which its key reads, is declared a key part (urd::key_part), so a lookup writes it.
template<>
struct urd::key_of<Placed>
{
    using type = urd::key<Bin, Placed>;
};

template<>
struct urd::data<Placed>
{
    urd::key<Placed> index;
    urd::index<Bin> bin;
    int weight = 0;

    data() = default;

    data(urd::index<Bin> bin_, int weight_) : index(), bin(bin_), weight(weight_) {}

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"bin", &data::bin, urd::key_part>, urd::field<"weight", &data::weight>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::Members<&data::weight> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<Bin, Placed> key() const noexcept { return urd::key<Bin, Placed>(bin, index); }
};

template<typename V>
struct urd::view_mixin<Placed, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) bin() const noexcept { return self().template member<&urd::record_of<V>::bin>(); }

    [[nodiscard]] decltype(auto) weight() const noexcept { return self().template member<&urd::record_of<V>::weight>(); }
};

/// Placed without its key part: its key reads its bin, which a lookup by identity would not write.
template<>
struct urd::key_of<Unplaced>
{
    using type = urd::key<Bin, Unplaced>;
};

template<>
struct urd::data<Unplaced>
{
    urd::key<Unplaced> index;
    urd::index<Bin> bin;
    int weight = 0;

    data() = default;

    data(urd::index<Bin> bin_, int weight_) : index(), bin(bin_), weight(weight_) {}

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"bin", &data::bin>, urd::field<"weight", &data::weight>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::Members<&data::weight> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<Bin, Unplaced> key() const noexcept { return urd::key<Bin, Unplaced>(bin, index); }
};

template<typename V>
struct urd::view_mixin<Unplaced, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) bin() const noexcept { return self().template member<&urd::record_of<V>::bin>(); }

    [[nodiscard]] decltype(auto) weight() const noexcept { return self().template member<&urd::record_of<V>::weight>(); }
};

template<typename V>
struct urd::view_mixin<Leaf, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) weight() const { return self().template member<&urd::record_of<V>::weight>(); }
};

template<typename V>
struct urd::view_mixin<Node, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) first() const { return self().template member<&urd::record_of<V>::first>(); }

    [[nodiscard]] decltype(auto) rest() const { return self().template member<&urd::record_of<V>::rest>(); }

    [[nodiscard]] decltype(auto) depth() const { return self().template member<&urd::record_of<V>::depth>(); }
};

template<>
struct urd::builder<Leaf, Nodes>
{
    urd::key<Leaf> index;
    int weight {};

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"weight", &builder::weight>> {}; }
};

template<>
struct urd::builder<Tagged, Nodes>
{
    urd::key<Tagged> index;
    int weight {};
    int note {};

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"weight", &builder::weight>, urd::field<"note", &builder::note>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::Members<&builder::weight> {}; }
};

template<>
struct urd::builder<Placed, Nodes>
{
    urd::key<Placed> index;
    urd::index<Bin> bin;
    int weight {};

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"bin", &builder::bin>, urd::field<"weight", &builder::weight>> {}; }
};

namespace
{
/// A leaf record stored at `at`.
urd::data<Leaf> stored_leaf(urd::index<Leaf> at, int weight)
{
    auto leaf = urd::data<Leaf>(weight);
    leaf.index = at;
    return leaf;
}

struct Nodes
{
    std::vector<urd::data<Leaf>> leaves;

    const urd::data<Leaf>& operator[](urd::index<Leaf> at) const { return leaves[at.value]; }

    std::vector<urd::data<Tagged>> tagged;

    const urd::data<Tagged>& operator[](urd::index<Tagged> at) const { return tagged[at.value]; }

    [[nodiscard]] urd::index_view<Tagged, Nodes> view(urd::index<Tagged> at) const { return { at, this }; }

    [[nodiscard]] urd::index_view<Leaf, Nodes> view(urd::index<Leaf> at) const { return { at, this }; }

    /// A leaf held in place, as its view here (the context owning leaves).
    [[nodiscard]] urd::borrowed_view<Leaf, Nodes> view(const urd::data<Leaf>& leaf) const { return { &leaf, this }; }

    const urd::data<Leaf>& operator[](LeafKey key) const { return leaves[key.slot]; }

    [[nodiscard]] urd::index_view<Leaf, Nodes, LeafKey> view(LeafKey key) const { return { key, this }; }

    /// Its number, as a repository's: its views compare by identity (urd::HasLayers).
    [[nodiscard]] std::size_t layer() const noexcept { return 0; }

    /// A builder of a leaf, shared (urd::Unpacks): of the one stored under `at`; counted, the last one handed out kept weakly.
    [[nodiscard]] std::shared_ptr<const urd::builder<Leaf, Nodes>> unpack(urd::index<Leaf> at) const
    {
        ++key_unpacks;
        return shared(leaves[at.value].weight);
    }

    [[nodiscard]] std::shared_ptr<const urd::builder<Leaf, Nodes>> shared(int weight) const
    {
        auto built = std::make_shared<urd::builder<Leaf, Nodes>>();
        built->weight = weight;
        last_unpacked = built;
        return built;
    }

    mutable int key_unpacks = 0;
    mutable std::weak_ptr<const urd::builder<Leaf, Nodes>> last_unpacked;
};

}  // namespace

// After Nodes: a child<Leaf, Nodes> asks whether Nodes views a leaf's key (urd::child_context), and a concept's answer
// on an incomplete Nodes would stay false.
template<>
struct urd::builder<Node, Nodes>
{
    urd::key<Node> index;
    urd::child<Leaf, Nodes> first;
    urd::Store<urd::sequence<urd::child<Leaf, Nodes>>> rest;
    int depth {};

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"first", &builder::first>, urd::field<"rest", &builder::rest>, urd::field<"depth", &builder::depth>> {}; }
};

namespace
{

using LeafBuilder = urd::builder<Leaf, Nodes>;
using NodeBuilder = urd::builder<Node, Nodes>;

using LeafPool = urd::Store<urd::slots<LeafBuilder>>;

/// The weights of a node's list, read element by element in whichever form it holds them.
std::vector<int> weights_of(const auto& node_view)
{
    auto weights = std::vector<int> {};
    for (const auto& leaf : node_view.rest())
        weights.push_back(urd::visit_view(leaf, [](const auto& view) { return view.weight(); }));
    return weights;
}

/// Inserts built leaves and nodes into Nodes, each a new index; an interned leaf is
/// Nodes' already.
struct InsertIntoNodes
{
    Nodes* nodes;
    std::vector<urd::data<Node>>* stored;

    urd::index<Leaf> operator()(urd::index<Leaf> leaf) const { return leaf; }

    urd::index<Leaf> operator()(const LeafBuilder& leaf) const
    {
        const auto at = urd::index<Leaf>(static_cast<std::uint32_t>(nodes->leaves.size()));
        nodes->leaves.push_back(stored_leaf(at, leaf.weight));
        return at;
    }

    urd::index<Leaf> operator()(const urd::data<Leaf>& leaf) const
    {
        const auto at = urd::index<Leaf>(static_cast<std::uint32_t>(nodes->leaves.size()));
        nodes->leaves.push_back(stored_leaf(at, leaf.weight));
        return at;
    }

    urd::index<Node> operator()(const urd::data<Node>& node) const
    {
        const auto at = urd::index<Node>(static_cast<std::uint32_t>(stored->size()));
        auto& copy = stored->emplace_back();
        copy.index = at;
        copy.first = node.first;
        copy.rest = node.rest;
        copy.depth = node.depth;
        return at;
    }
};

/// The weight of a leaf, read as it is resolved: a view, or a child in whichever form it is held.
int weight_of(const auto& leaf)
{
    return urd::visit_view(leaf, [](const auto& view) { return view.weight(); });
}

}  // namespace

/// A leaf's key resolved as any key: the view its context makes of it.
template<>
struct urd::resolution<LeafKey>
{
    template<typename C>
    static auto of(LeafKey key, const C& context)
    { return context.view(key); }
};

// A builder holds a stored kind's key as a child, never as a plain key, at any depth; a key of a kind no store numbers is
// a value it holds as it is.
static_assert(!urd::detail::holds_stored_key<urd::child<Leaf, Nodes>>());
static_assert(!urd::detail::holds_stored_key<std::optional<std::pair<urd::child<Leaf, Nodes>, int>>>());
static_assert(urd::detail::holds_stored_key<urd::index<Leaf>>());
static_assert(urd::detail::holds_stored_key<urd::Store<urd::sequence<std::variant<int, urd::index<Leaf>>>>>());
// A child of an interned kind holds its key or a builder.
static_assert(std::same_as<urd::child<Leaf, Nodes>::variant_type, std::variant<urd::key<Leaf>, urd::built_child<Leaf, Nodes>>>);

// A record's list of values is written from a builder's (detail::store): the same values, in another container.
// A builder's fields are written from what they take (urd::assign: in place, a list element by element, its surplus
// erased; urd::append: one element more), and a builder from its record (urd::fill: field by field).
TEST(Builder, AssignsItsFieldsFromWhatTheyTake)
{
    auto node = urd::builder<Node, Nodes> {};
    urd::assign(node.rest, urd::Store<urd::sequence<urd::index<Leaf>>, urd::flat> { urd::index<Leaf>(1), urd::index<Leaf>(2), urd::index<Leaf>(3) });
    ASSERT_EQ(node.rest.size(), 3U);
    EXPECT_EQ(std::get<urd::index<Leaf>>(node.rest[2]), urd::index<Leaf>(3));
    urd::assign(node.rest, std::vector<urd::index<Leaf>> { urd::index<Leaf>(4) });
    ASSERT_EQ(node.rest.size(), 1U);
    EXPECT_EQ(std::get<urd::index<Leaf>>(node.rest[0]), urd::index<Leaf>(4));
    urd::append(node.rest, urd::index<Leaf>(5));
    ASSERT_EQ(node.rest.size(), 2U);
    EXPECT_EQ(std::get<urd::index<Leaf>>(node.rest[1]), urd::index<Leaf>(5));

    auto optional = std::optional<std::pair<urd::child<Leaf, Nodes>, int>> {};
    urd::assign(optional, urd::flat_optional<urd::flat_pair<urd::index<Leaf>, int>>(urd::flat_pair<urd::index<Leaf>, int> { urd::index<Leaf>(6), 7 }));
    ASSERT_TRUE(optional.has_value());
    EXPECT_EQ(std::get<urd::index<Leaf>>(optional.value().first), urd::index<Leaf>(6));
    EXPECT_EQ(optional.value().second, 7);

    auto term = std::variant<urd::child<Leaf, Nodes>, int> {};
    urd::assign(term, urd::flat_variant<urd::index<Leaf>, int>(8));  // at the record's position
    ASSERT_EQ(term.index(), 1U);
    EXPECT_EQ(std::get<1>(term), 8);
    urd::assign(term, urd::index<Leaf>(9));  // into the alternative that takes it
    ASSERT_EQ(term.index(), 0U);
    EXPECT_EQ(std::get<urd::index<Leaf>>(std::get<0>(term)), urd::index<Leaf>(9));

    auto filled = urd::builder<Node, Nodes> {};
    urd::fill(filled, urd::data<Node>(urd::index<Leaf>(1), urd::Store<urd::sequence<urd::index<Leaf>>, urd::flat> { urd::index<Leaf>(2) }, 4));
    EXPECT_EQ(std::get<urd::index<Leaf>>(filled.first), urd::index<Leaf>(1));
    ASSERT_EQ(filled.rest.size(), 1U);
    EXPECT_EQ(filled.depth, 4);
}

TEST(Builder, StoresAListOfValuesFromAnotherContainer)
{
    auto stored = urd::Store<urd::sequence<int>, urd::flat> {};
    urd::detail::store(stored, std::vector<int> { 1, 2, 3 });
    EXPECT_EQ(stored.size(), 3U);
    EXPECT_EQ(stored[2], 3);
}

namespace
{
struct Label  // a key of no record: a value
{
};
}  // namespace

static_assert(!urd::detail::holds_stored_key<urd::index<Label>>());  // a key of a kind no store numbers: a value
static_assert(std::same_as<urd::child_variant<boost::mp11::mp_list<Leaf>, Nodes>, std::variant<urd::child<Leaf, Nodes>>>);

TEST(Builder, ReadsItsChildrenInEachForm)
{
    auto nodes = Nodes {};
    nodes.leaves.push_back(stored_leaf(urd::index<Leaf>(0), 3));

    auto pool = LeafPool {};
    auto node = NodeBuilder {};
    node.first = urd::index<Leaf>(0);
    urd::builder_of(node.rest.emplace_back(), pool).weight = 7;
    node.rest.emplace_back(urd::index<Leaf>(0));

    const auto view = urd::resolve(node, nodes);
    static_assert(std::same_as<decltype(view), const urd::borrowed_view<Node, Nodes, NodeBuilder>>);
    EXPECT_EQ(weight_of(view.first()), 3);
    EXPECT_EQ(weights_of(view), (std::vector<int> { 7, 3 }));

    // A record's member reads as a view of its kind, a builder's as a child view (of the views of its forms): both read
    // as a Leaf (urd::ReadsAs); the builder view itself is a view of a Node.
    static_assert(urd::ReadsAs<decltype(nodes.view(urd::index<Leaf>(0))), Leaf>);
    static_assert(urd::ReadsAs<decltype(view.first()), Leaf>);
    static_assert(!urd::ViewOf<decltype(view.first()), Leaf>);
    static_assert(urd::ViewOf<decltype(view), Node> && !urd::ReadsAs<decltype(view), Leaf>);

    // A child copied from a reading: an interned one as it is; a built one is its holder's, not copied.
    auto copied = urd::child<Leaf, Nodes> {};
    urd::copy_child(copied, view.first());
    EXPECT_EQ(weight_of(urd::resolve(std::as_const(copied), nodes)), 3);
    EXPECT_THROW(urd::copy_child(copied, urd::resolve(std::as_const(node.rest[0]), nodes)), std::bad_variant_access);

    // A reading's interned view: an interned one's, else none (a built record has no key).
    EXPECT_EQ(urd::interned_view(view.first()).index(), urd::index<Leaf>(0));
    EXPECT_THROW((void) urd::interned_view(urd::resolve(std::as_const(node.rest[0]), nodes)), std::bad_variant_access);

    // A reading is the interned record only where it is interned: a built one of the same weight is another record.
    EXPECT_TRUE(urd::is_interned_as(view.first(), nodes.view(urd::index<Leaf>(0))));
    EXPECT_TRUE(urd::is_interned_as(nodes.view(urd::index<Leaf>(0)), nodes.view(urd::index<Leaf>(0))));
}

TEST(ChildView, ReadsEachFormWithItsKindsGettersAndComparesAsItsForm)
{
    auto nodes = Nodes {};
    nodes.leaves.push_back(stored_leaf(urd::index<Leaf>(0), 3));

    auto pool = LeafPool {};
    auto node = NodeBuilder {};
    node.first = urd::index<Leaf>(0);
    urd::builder_of(node.rest.emplace_back(), pool).weight = 7;
    node.rest.emplace_back(urd::index<Leaf>(0));
    const auto view = urd::resolve(node, nodes);

    // A builder's child reads as a child view, with the kind's getters whatever it holds: a builder or a key.
    static_assert(urd::ChildView<decltype(view.first())>);
    static_assert(std::same_as<decltype(view.first()), urd::child_view<Leaf, Nodes, urd::key<Leaf>>>);  // its kind, context, key
    auto weights = std::vector<int> {};
    for (const auto leaf : view.rest())
        weights.push_back(leaf.weight());
    EXPECT_EQ(weights, (std::vector<int> { 7, 3 }));
    EXPECT_EQ(view.first().weight(), 3);

    // It compares as the view of its form: two readings of one interned leaf are equal; a built leaf is another reading,
    // whatever its fields.
    EXPECT_EQ(view.first(), urd::resolve(std::as_const(node.rest[1]), nodes));
    EXPECT_NE(view.first(), urd::resolve(std::as_const(node.rest[0]), nodes));

    // Its form, where a reader needs it: interned (its key), built (its builder's view).
    EXPECT_EQ(urd::interned_view(view.first()).index(), urd::index<Leaf>(0));
    EXPECT_EQ(urd::built_view(urd::resolve(std::as_const(node.rest[0]), nodes)).weight(), 7);
}

// A child view unpacked: a built one the builder itself, an interned one the builder its context unpacks it into, kept
// while a copy of the view lives.
TEST(ChildView, UnpacksEachFormThroughItsContext)
{
    auto nodes = Nodes {};
    nodes.leaves.push_back(stored_leaf(urd::index<Leaf>(0), 3));

    auto pool = LeafPool {};
    auto node = NodeBuilder {};
    urd::builder_of(node.rest.emplace_back(), pool).weight = 7;
    node.rest.emplace_back(urd::index<Leaf>(0));

    const auto built = urd::unpacked(urd::resolve(std::as_const(node.rest[0]), nodes));
    EXPECT_EQ(&urd::record(built), &urd::built(node.rest[0]));
    EXPECT_EQ(nodes.key_unpacks, 0);

    {
        auto interned = std::optional(urd::unpacked(urd::resolve(std::as_const(node.rest[1]), nodes)));
        EXPECT_EQ(nodes.key_unpacks, 1);
        EXPECT_EQ(interned->weight(), 3);
        const auto copy = *interned;
        interned.reset();
        EXPECT_FALSE(nodes.last_unpacked.expired());
        EXPECT_EQ(copy.weight(), 3);
    }
    EXPECT_TRUE(nodes.last_unpacked.expired());
}

// A child view packed: the record of what it holds, its own: a built one its builder packed (its index the builder's),
// an interned one its stored record read out (its index the key).
TEST(ChildView, PacksTheRecordOfEachForm)
{
    auto nodes = Nodes {};
    nodes.leaves.push_back(stored_leaf(urd::index<Leaf>(0), 3));

    auto pool = LeafPool {};
    auto node = NodeBuilder {};
    auto& built = urd::builder_of(node.rest.emplace_back(), pool);
    built.weight = 7;
    built.index = urd::index<Leaf>(4);
    node.rest.emplace_back(urd::index<Leaf>(0));

    static_assert(urd::Packable<decltype(urd::resolve(std::as_const(node.rest[0]), nodes))>);

    const auto packed_built = urd::pack(urd::resolve(std::as_const(node.rest[0]), nodes));
    static_assert(std::same_as<decltype(packed_built), const urd::data<Leaf>>);
    EXPECT_EQ(packed_built.weight, 7);
    EXPECT_EQ(packed_built.index, urd::index<Leaf>(4));

    const auto packed_interned = urd::pack(urd::resolve(std::as_const(node.rest[1]), nodes));
    EXPECT_EQ(packed_interned.weight, 3);
    EXPECT_EQ(packed_interned.index, urd::index<Leaf>(0));
}

TEST(ChildView, AChildRangeIsAsCapableAsItsFormsRanges)
{
    // Random access where every form's range has it: indexed, iterator arithmetic, sized.
    using Indexed = urd::child_range<int, std::vector<int>, std::span<const int>>;
    static_assert(std::ranges::random_access_range<Indexed> && std::ranges::sized_range<Indexed>);
    const auto values = std::vector<int> { 5, 6, 7 };
    const auto range = Indexed(Indexed::form_type(std::in_place_index<1>, std::span<const int>(values)));
    EXPECT_EQ(range[1], 6);
    EXPECT_EQ(*(range.begin() + 2), 7);
    EXPECT_EQ(range.end() - range.begin(), 3);
    EXPECT_EQ(range.size(), 3U);
    EXPECT_TRUE(range.begin() < range.end());

    // Forward only where one form's range is.
    using Listed = urd::child_range<int, std::vector<int>, std::list<int>>;
    static_assert(std::ranges::forward_range<Listed> && !std::ranges::random_access_range<Listed>);
    const auto listed = Listed(Listed::form_type(std::in_place_index<1>, std::list<int> { 1, 2 }));
    EXPECT_EQ(std::vector<int>(listed.begin(), listed.end()), (std::vector<int> { 1, 2 }));
}

TEST(Builder, AHandleGivesItsRecordBackToItsPool)
{
    auto pool = LeafPool {};
    const LeafBuilder* first = nullptr;
    {
        auto held = pool.make_handle();
        held->weight = 3;
        first = held.get();
    }
    // The same slot, emptied as it came back.
    const auto again = pool.make_handle();
    EXPECT_EQ(again.get(), first);
    EXPECT_EQ(again->weight, 0);
}

TEST(Builder, AHandleGivesItsChildrenBackWithIt)
{
    auto leaves = LeafPool {};
    auto nodes = urd::Store<urd::slots<NodeBuilder>> {};
    const LeafBuilder* leaf = nullptr;
    {
        auto node = nodes.make_handle();
        auto& built = urd::builder_of(node->rest.emplace_back(), leaves);
        built.weight = 7;
        leaf = &built;
    }
    // The node went back emptied, its list cleared: its built leaf is back in its pool, emptied too.
    const auto again = leaves.make_handle();
    EXPECT_EQ(again.get(), leaf);
    EXPECT_EQ(again->weight, 0);
}

// A pooled builder shared (urd::share): its handle in a slot of the holders, whose control blocks the holders pool too;
// the builder goes back to its pool with the last copy, and what the share keeps alive goes only after that.
TEST(Builder, ASharedHandleGivesItsRecordBackWithTheLastCopy)
{
    auto pool = LeafPool {};
    auto holders = urd::Store<urd::slots<urd::handle<LeafBuilder>>> {};
    const LeafBuilder* leaf = nullptr;
    auto back_before_keep = false;
    auto keep = std::shared_ptr<int>(new int(0),
                                     [&](const int* kept)
                                     {
                                         // The builder's slot is free again when what the share keeps goes.
                                         back_before_keep = pool.make_handle().get() == leaf;
                                         delete kept;
                                     });
    const auto kept = std::weak_ptr<int>(keep);
    {
        auto held = pool.make_handle();
        held->weight = 4;
        leaf = held.get();
        const auto shared = urd::share(holders, std::move(held), std::move(keep));
        const auto copy = shared;  // NOLINT(performance-unnecessary-copy-initialization): a copy of the share is what is read
        EXPECT_EQ(copy.get(), leaf);
        EXPECT_EQ(copy->weight, 4);
        EXPECT_FALSE(kept.expired());
    }
    EXPECT_TRUE(kept.expired());
    EXPECT_TRUE(back_before_keep);
    const auto again = pool.make_handle();
    EXPECT_EQ(again.get(), leaf);
    EXPECT_EQ(again->weight, 0);
}

// A builder and the record it interns to read the same content: they hash and compare alike by it (urd::hash_content,
// urd::equal_content), a child built in the one and interned in the other; another depth is other content.
TEST(Builder, HashesAndComparesByContentAsItsRecord)
{
    auto nodes = Nodes {};
    nodes.leaves.push_back(stored_leaf(urd::index<Leaf>(0), 3));
    nodes.leaves.push_back(stored_leaf(urd::index<Leaf>(1), 5));
    auto record = urd::data<Node> {};
    record.first = urd::index<Leaf>(1);
    record.rest.push_back(urd::index<Leaf>(0));
    record.depth = 4;

    auto pool = LeafPool {};
    auto node = NodeBuilder {};
    node.first = urd::index<Leaf>(1);
    urd::builder_of(node.rest.emplace_back(), pool).weight = 3;
    node.depth = 4;

    const auto built = urd::borrowed_view<Node, Nodes, NodeBuilder> { &node, &nodes };
    const auto stored = urd::borrowed_view<Node, Nodes> { &record, &nodes };
    EXPECT_EQ(urd::hash_content(built), urd::hash_content(stored));
    EXPECT_TRUE(urd::equal_content(built, stored));
    node.depth = 5;
    EXPECT_FALSE(urd::equal_content(built, stored));
}

TEST(Builder, AChildIsBuiltFromItsPool)
{
    auto pool = LeafPool {};
    auto node = NodeBuilder {};
    auto nodes = Nodes {};
    urd::builder_of(node.first, pool).weight = 5;
    ASSERT_EQ(node.first.index(), 1U);
    EXPECT_EQ(std::get<1>(node.first)->weight, 5);
    EXPECT_EQ(&urd::builder_of(node.first, pool), std::get<1>(node.first).get());
}

namespace
{
/// A storage of pools of many kinds, as urd::ChecksOutBuilders names it: a builder of a kind it pools (here a leaf)
/// checked out of that kind's pool.
struct LeafStorage
{
    template<typename T>
        requires std::same_as<T, Leaf>
    [[nodiscard]] urd::built_child<T, Nodes> checkout()
    { return leaves.make_handle(); }

    LeafPool leaves;
};
}  // namespace

static_assert(urd::ChecksOutBuilders<LeafStorage, Leaf, Nodes>);
static_assert(!urd::ChecksOutBuilders<LeafStorage, Node, Nodes>);  // a kind it does not pool

TEST(Builder, AChildIsBuiltFromAStorageOfItsKind)
{
    auto storage = LeafStorage {};
    auto node = NodeBuilder {};
    urd::builder_of(node.first, storage).weight = 5;
    ASSERT_EQ(node.first.index(), 1U);
    EXPECT_EQ(std::get<1>(node.first)->weight, 5);
    EXPECT_EQ(&urd::builder_of(node.first, storage), std::get<1>(node.first).get());
}

// The alternative of a kind a variant member holds is built like a child: switched to where it holds another, its builder
// kept where it holds that one built already.
TEST(Builder, AVariantMembersAlternativeIsBuiltFromAStorageOfItsKind)
{
    auto storage = LeafStorage {};
    auto term = std::variant<int, urd::child<Leaf, Nodes>> {};
    ASSERT_EQ(term.index(), 0U);
    urd::builder_of<Leaf>(term, storage).weight = 5;
    ASSERT_EQ(term.index(), 1U);
    auto& leaf = urd::builder_of<Leaf>(term, storage);
    EXPECT_EQ(leaf.weight, 5);
    EXPECT_EQ(&leaf, std::get<1>(std::get<1>(term)).get());
}

TEST(Builder, InternsItsChildrenFirst)
{
    auto nodes = Nodes {};
    nodes.leaves.push_back(stored_leaf(urd::index<Leaf>(0), 3));
    auto pool = LeafPool {};
    auto node = NodeBuilder {};
    node.first = urd::index<Leaf>(0);
    urd::builder_of(node.rest.emplace_back(), pool).weight = 7;
    node.rest.emplace_back(urd::index<Leaf>(0));
    node.depth = 2;

    auto stored = std::vector<urd::data<Node>> {};
    auto record = urd::data<Node> {};
    const auto at = urd::insert(node, record, InsertIntoNodes { &nodes, &stored });
    ASSERT_EQ(at, urd::index<Node>(0));
    const auto& interned = stored[0];
    EXPECT_EQ(interned.first, urd::index<Leaf>(0));
    ASSERT_EQ(interned.rest.size(), 2U);
    EXPECT_EQ(nodes.leaves[interned.rest[0].value].weight, 7);
    EXPECT_EQ(interned.rest[1], urd::index<Leaf>(0));
    EXPECT_EQ(interned.depth, 2);
}

namespace
{
/// An insert that gives each built leaf it interns its record's key back, as a repository's insert does: it takes the
/// built leaf writable.
struct InsertGivingBack
{
    Nodes* nodes;

    urd::index<Leaf> operator()(urd::index<Leaf> leaf) const { return leaf; }

    urd::index<Leaf> operator()(LeafBuilder& leaf) const
    {
        const auto at = urd::index<Leaf>(static_cast<std::uint32_t>(nodes->leaves.size()));
        nodes->leaves.push_back(stored_leaf(at, leaf.weight));
        leaf.index = at;
        return at;
    }

    urd::index<Leaf> operator()(const urd::data<Leaf>& leaf) const
    {
        const auto at = urd::index<Leaf>(static_cast<std::uint32_t>(nodes->leaves.size()));
        nodes->leaves.push_back(stored_leaf(at, leaf.weight));
        return at;
    }

    urd::index<Node> operator()(const urd::data<Node>& /*node*/) const { return urd::index<Node>(0); }
};
}  // namespace

TEST(Builder, AWrittenSourceHandsItsBuiltChildrenOutWritable)
{
    auto nodes = Nodes {};
    auto pool = LeafPool {};
    auto node = NodeBuilder {};
    node.first = urd::index<Leaf>(0);
    nodes.leaves.push_back(stored_leaf(urd::index<Leaf>(0), 3));
    urd::builder_of(node.rest.emplace_back(), pool).weight = 7;
    auto record = urd::data<Node> {};
    static_cast<void>(urd::insert(node, record, InsertGivingBack { &nodes }));
    // The built child was given its key, through the source written into.
    EXPECT_EQ(urd::built(node.rest[0]).index, urd::index<Leaf>(1));
    EXPECT_EQ(record.rest[0], urd::index<Leaf>(1));
}

static_assert(urd::LookedUpByFields<Tagged>);
static_assert(urd::LookedUpByFields<Node>);
static_assert(urd::LookedUpByFields<Placed>);
// Its key reads its bin, which neither identifies it nor is declared a key part: no lookup by identity.
static_assert(!urd::LookedUpByFields<Unplaced>);

TEST(Builder, ALookupByIdentityWritesOnlyTheFieldsThatIdentifyTheRecord)
{
    auto built = urd::builder<Tagged, Nodes> {};
    built.weight = 3;
    built.note = 9;
    auto scratch = urd::data<Tagged> {};
    scratch.note = 1;
    urd::map_lookup_children(built, scratch, [](const auto& form) { return form; });
    EXPECT_EQ(scratch.weight, 3);
    EXPECT_EQ(scratch.note, 0);  // emptied: nothing of an earlier record
}

TEST(Builder, ALookupWritesTheMembersItsKeyIsReadFrom)
{
    auto built = urd::builder<Placed, Nodes> {};
    built.bin = urd::index<Bin>(2);
    built.weight = 3;
    auto scratch = urd::data<Placed> {};
    urd::map_lookup_children(built, scratch, [](const auto& form) { return form; });
    EXPECT_EQ(scratch.weight, 3);
    EXPECT_EQ(urd::get<Bin>(scratch.key()), urd::index<Bin>(2));  // the slot its key's known part selects
}

TEST(Builder, AFoundRecordGivesItsBuilderWhatDoesNotIdentifyItAndItsKey)
{
    auto nodes = Nodes {};
    auto& stored = nodes.tagged.emplace_back();
    stored.index = urd::index<Tagged>(0);
    stored.weight = 3;
    stored.note = 7;
    auto built = urd::builder<Tagged, Nodes> {};
    built.weight = 4;  // an identifying field: left as it is
    urd::build_found_from(nodes.view(urd::index<Tagged>(0)), built);
    EXPECT_EQ(built.note, 7);
    EXPECT_EQ(built.weight, 4);
    EXPECT_EQ(built.index, urd::index<Tagged>(0));
}

TEST(Builder, AChildsKeyIsTheOneItsViewNames)
{
    auto nodes = Nodes {};
    nodes.leaves.push_back(stored_leaf(urd::index<Leaf>(0), 3));
    const auto keyed = urd::child<Leaf, Nodes, LeafKey>(LeafKey { 0 });
    const auto read = urd::resolve(keyed, nodes);
    EXPECT_EQ(weight_of(read), 3);
    EXPECT_EQ(urd::inserted_index(nodes.view(LeafKey { 0 })), LeafKey { 0 });
    EXPECT_EQ(weight_of(nodes.view(LeafKey { 0 })), 3);  // a view as it is
}

// A child owns no memory of its own: a pooled form's record belongs to its pool. A variant owns what it holds.
TEST(Builder, AChildOwnsNoMemoryOfItsOwn)
{
    auto nodes = Nodes {};
    auto pool = LeafPool {};
    auto node = NodeBuilder {};
    urd::builder_of(node.first, pool).weight = 5;
    EXPECT_EQ(urd::memory_usage(node.first), 0U);
    // A builder owns what its fields own: its list of children, not their records.
    node.rest.resize(8);
    EXPECT_EQ(urd::memory_usage(node), urd::memory_usage(node.rest));
    EXPECT_GE(urd::memory_usage(node), 8 * sizeof(urd::child<Leaf, Nodes>));
    const auto text = std::variant<int, std::string>(std::string(200, 'x'));
    EXPECT_GE(urd::memory_usage(text), 200U);
}

// A child may own its builder on the heap (urd::make_owned: where no pool is at hand, as a builder made in Python): the
// handle owns what its builder owns, and is cloned onto the heap.
TEST(Builder, AnOwnedChildOwnsItsRecord)
{
    auto node = NodeBuilder {};
    node.first.emplace<1>(urd::make_owned<LeafBuilder>());
    std::get<1>(node.first)->weight = 4;
    EXPECT_TRUE(urd::is_owned(std::get<1>(node.first)));
    EXPECT_GE(urd::memory_usage(node.first), sizeof(LeafBuilder));
    const auto copy = urd::clone(node);
    EXPECT_TRUE(urd::is_owned(std::get<1>(copy.first)));
    EXPECT_NE(std::get<1>(copy.first).get(), std::get<1>(node.first).get());
    EXPECT_EQ(std::get<1>(copy.first)->weight, 4);
}

namespace
{
/// A value made for a key (its width, say), as a keyed Store of slots makes one.
struct Sized
{
    explicit Sized(int width_) : width(width_) {}

    int width = 0;
    int uses = 0;
};
}  // namespace

// A keyed Store of slots hands out handles too: a slot given back under its key is handed out again for that key only.
TEST(Builder, AKeyedHandleGoesBackUnderItsKey)
{
    auto sized = urd::Store<urd::slots<Sized>, urd::keyed<int>>();
    const Sized* two = nullptr;
    {
        auto held = sized.make_handle(2);
        held->uses = 1;
        two = held.get();
    }
    auto other = sized.make_handle(3);
    EXPECT_NE(other.get(), two);
    EXPECT_EQ(other->width, 3);
    const auto again = sized.make_handle(2);
    EXPECT_EQ(again.get(), two);
    EXPECT_EQ(again->uses, 1);  // as it was given back
}

// A builder is filled from a record read through its context, each child as the view f gives (here: as it is), and is
// cleared for reuse.
TEST(Builder, IsBuiltFromARecordAndClearedForReuse)
{
    auto nodes = Nodes {};
    nodes.leaves.push_back(stored_leaf(urd::index<Leaf>(0), 3));
    nodes.leaves.push_back(stored_leaf(urd::index<Leaf>(1), 5));
    auto record = urd::data<Node> {};
    record.first = urd::index<Leaf>(1);
    record.rest.push_back(urd::index<Leaf>(0));
    record.depth = 4;
    const auto source = urd::borrowed_view<Node, Nodes> { &record, &nodes };

    auto node = NodeBuilder {};
    urd::build_from(source, node, [](const auto& leaf) { return leaf; });
    EXPECT_EQ(weight_of(urd::resolve(node.first, nodes)), 5);
    ASSERT_EQ(node.rest.size(), 1U);
    EXPECT_EQ(weight_of(urd::resolve(node.rest[0], nodes)), 3);
    EXPECT_EQ(node.depth, 4);

    urd::clear_fields(node);
    EXPECT_TRUE(node.rest.empty());
    EXPECT_EQ(node.depth, 0);
}

// A record's variant members, inside a vector, map to a builder's and back (each overload reaches the others).
TEST(Builder, MapsVariantsInsideVectorsBothWays)
{
    using Term = urd::flat_variant<urd::index<Leaf>, int>;
    using BuiltTerm = std::variant<urd::child<Leaf, Nodes>, int>;
    auto nodes = Nodes {};
    nodes.leaves.push_back(stored_leaf(urd::index<Leaf>(0), 3));
    auto terms = urd::Store<urd::sequence<Term>, urd::flat> {};
    terms.push_back(Term { urd::index<Leaf>(0) });
    terms.push_back(Term { 7 });

    auto built = urd::Store<urd::sequence<BuiltTerm>> {};
    urd::assign(built, terms);
    ASSERT_EQ(built.size(), 2U);
    EXPECT_EQ(weight_of(urd::resolve(std::get<0>(built[0]), nodes)), 3);
    EXPECT_EQ(std::get<1>(built[1]), 7);
}

namespace
{
struct Wide
{
    using storage = urd::interned;
};

/// A plain value of its own type at each position N.
template<std::size_t N>
struct Alternative
{
    int value = 0;

    friend bool operator==(const Alternative&, const Alternative&) = default;
};

template<typename Positions>
struct WideTermOf;

template<std::size_t... N>
struct WideTermOf<std::index_sequence<N...>>
{
    using type = urd::flat_variant<urd::index<Leaf>, Alternative<N>...>;
    using built = std::variant<urd::child<Leaf, Nodes>, Alternative<N>...>;
};

/// A variant of 40 alternatives: a leaf, then 39 plain values; and its builder's counterpart (the leaf a child).
using WideTerm = WideTermOf<std::make_index_sequence<39>>::type;
using WideBuilt = WideTermOf<std::make_index_sequence<39>>::built;
}  // namespace

template<>
struct urd::data<Wide>
{
    urd::key<Wide> index;
    WideTerm term;

    data() = default;

    explicit data(WideTerm term_) : index(), term(std::move(term_)) {}

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"term", &data::term>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<Wide> key() const noexcept { return urd::key<Wide>(index); }
};

template<typename V>
struct urd::view_mixin<Wide, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) term() const noexcept { return self().template member<&urd::record_of<V>::term>(); }
};

template<>
struct urd::builder<Wide, Nodes>
{
    urd::key<Wide> index;
    WideBuilt term;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"term", &builder::term>> {}; }
};

// A variant of many alternatives is built from a record and written back through a builder at any position: its
// alternatives are folded over, not recursed through, so the instantiation depth does not grow with their number.
TEST(Builder, MapsAVariantOfManyAlternativesBothWays)
{
    auto nodes = Nodes {};
    nodes.leaves.push_back(stored_leaf(urd::index<Leaf>(0), 3));

    auto built = WideBuilt {};
    urd::assign(built, WideTerm { Alternative<38> { 5 } });
    ASSERT_EQ(built.index(), 39U);
    EXPECT_EQ(std::get<39>(built).value, 5);
    urd::assign(built, WideTerm { urd::index<Leaf>(0) });
    ASSERT_EQ(built.index(), 0U);
    EXPECT_EQ(weight_of(urd::resolve(std::get<0>(built), nodes)), 3);

    auto wide = urd::builder<Wide, Nodes> {};
    auto scratch = urd::data<Wide> {};
    // An interned leaf keeps its key; a built leaf would be interned (here: at 1).
    const auto key = []<typename C>(const C& child) -> urd::index<Leaf>
    {
        if constexpr (std::same_as<C, urd::index<Leaf>>)
            return child;
        else
            return urd::index<Leaf>(1);
    };
    wide.term.template emplace<20>(Alternative<19> { 7 });
    urd::map_children<Wide>(wide, scratch, key);
    EXPECT_EQ(cista::get<Alternative<19>>(scratch.term).value, 7);
    wide.term.template emplace<0>(urd::index<Leaf>(0));
    urd::map_children<Wide>(wide, scratch, key);
    EXPECT_EQ(cista::get<urd::index<Leaf>>(scratch.term), urd::index<Leaf>(0));
}

// A builder that holds a built child (its child owns its builder by a unique handle) is copied deeply, by urd::clone as
// by its copy constructor: each built child into a slot of its own of the same pool, interned
// children and values as they are.
TEST(Builder, IsClonedWithItsChildren)
{
    static_assert(std::copy_constructible<NodeBuilder> && std::is_copy_assignable_v<NodeBuilder> && !urd::CopiedAsIs<NodeBuilder>);
    static_assert(urd::CopiedAsIs<LeafBuilder>);  // no child: copied as it is

    auto nodes = Nodes {};
    nodes.leaves.push_back(stored_leaf(urd::index<Leaf>(0), 3));
    auto pool = LeafPool {};
    auto node = NodeBuilder {};
    node.first = urd::index<Leaf>(0);
    urd::builder_of(node.rest.emplace_back(), pool).weight = 7;
    node.rest.emplace_back(urd::index<Leaf>(0));
    node.depth = 2;

    auto copy = urd::clone(node);
    EXPECT_EQ(weights_of(urd::resolve(copy, nodes)), (std::vector<int> { 7, 3 }));
    EXPECT_EQ(weight_of(urd::resolve(std::as_const(copy.first), nodes)), 3);
    EXPECT_EQ(copy.depth, 2);
    // The built child has a builder of its own, in the same pool.
    EXPECT_NE(std::get<1>(copy.rest[0]).get(), std::get<1>(node.rest[0]).get());
    std::get<1>(copy.rest[0])->weight = 8;
    EXPECT_EQ(weights_of(urd::resolve(node, nodes)), (std::vector<int> { 7, 3 }));
    EXPECT_EQ(weights_of(urd::resolve(copy, nodes)), (std::vector<int> { 8, 3 }));

    // A cloned slot goes back to its pool with its copy.
    const auto* cloned = std::get<1>(copy.rest[0]).get();
    copy = NodeBuilder {};
    EXPECT_EQ(&urd::builder_of(copy.first, pool), cloned);

    // A keyed slot is drawn under its key, so its handle is not cloned.
    auto sized = urd::Store<urd::slots<Sized>, urd::keyed<int>>();
    const auto two = sized.make_handle(2);
    EXPECT_THROW((void) urd::clone(two), std::logic_error);
}

// Assigned (urd::clone_into), a builder is copied into what it holds: its built children's builders copied in
// place, a child it lacks drawn from the source's pool, one it has beyond the source's given back; once it has grown,
// copying allocates nothing.
TEST(Builder, IsAssignedIntoWhatItHolds)
{
    if (!urd::testing::counts_allocations)
        GTEST_SKIP() << "allocations are not counted under ThreadSanitizer";
    auto nodes = Nodes {};
    nodes.leaves.push_back(stored_leaf(urd::index<Leaf>(0), 3));
    auto pool = LeafPool {};
    auto node = NodeBuilder {};
    node.first = urd::index<Leaf>(0);
    urd::builder_of(node.rest.emplace_back(), pool).weight = 7;
    node.rest.emplace_back(urd::index<Leaf>(0));
    node.depth = 2;

    auto copy = NodeBuilder {};
    copy = node;
    EXPECT_EQ(weights_of(urd::resolve(copy, nodes)), (std::vector<int> { 7, 3 }));
    const auto* built = std::get<1>(copy.rest[0]).get();
    EXPECT_NE(built, std::get<1>(node.rest[0]).get());

    // Again, warm: its records reused, nothing allocated.
    std::get<1>(node.rest[0])->weight = 8;
    node.depth = 3;
    {
        const auto counted = urd::testing::Counted();
        copy = node;
    }
    EXPECT_EQ(urd::testing::counts().allocations, 0);
    EXPECT_EQ(std::get<1>(copy.rest[0]).get(), built);
    EXPECT_EQ(weights_of(urd::resolve(copy, nodes)), (std::vector<int> { 8, 3 }));
    EXPECT_EQ(copy.depth, 3);

    // A shorter source: the child beyond it goes back to its pool.
    node.rest.pop_back();
    copy = node;
    EXPECT_EQ(weights_of(urd::resolve(copy, nodes)), (std::vector<int> { 8 }));
}

namespace
{
/// A record whose values are children or plain values by their position (urd::element_children): even positions name
/// leaves of Nodes, odd ones are plain numbers.
struct Mixed
{
    using storage = urd::interned;
};
}  // namespace

template<>
struct urd::data<Mixed>
{
    urd::key<Mixed> index;
    urd::Store<urd::sequence<std::uint32_t>, urd::flat> values;

    data() = default;

    explicit data(urd::Store<urd::sequence<std::uint32_t>, urd::flat> values_) : index(), values(std::move(values_)) {}

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"values", &data::values>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<Mixed> key() const noexcept { return urd::key<Mixed>(index); }
};

template<typename V>
struct urd::view_mixin<Mixed, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) values() const { return self().template member<&urd::record_of<V>::values>(); }
};

template<>
struct urd::builder<Mixed, Nodes>
{
    urd::key<Mixed> index;
    urd::Store<urd::sequence<std::uint32_t>> values;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"values", &builder::values>> {}; }
};

template<>
struct urd::element_children<&urd::data<Mixed>::values>
{
    using child_type = urd::index<Leaf>;

    template<typename R, typename C>
    [[nodiscard]] static bool is_child(const R& /*stored*/, const C& /*context*/, std::size_t position) noexcept
    { return position % 2 == 0; }

    [[nodiscard]] static child_type child(std::uint32_t element) noexcept { return child_type(element); }

    [[nodiscard]] static std::uint32_t element(child_type child) noexcept { return child.value; }
};

static_assert(urd::HasElementChildren<&urd::data<Mixed>::values> && !urd::HasElementChildren<&urd::data<Node>::rest>);

// A member whose elements are children by their position is built element by element: each child as f gives for the
// view of what it names, each plain value as it is.
TEST(Builder, BuildsElementChildrenByTheirPosition)
{
    auto nodes = Nodes {};
    nodes.leaves.push_back(stored_leaf(urd::index<Leaf>(0), 3));
    nodes.leaves.push_back(stored_leaf(urd::index<Leaf>(1), 5));
    const auto record = urd::data<Mixed>(urd::Store<urd::sequence<std::uint32_t>, urd::flat> { 0, 7, 1, 9 });
    const auto source = urd::borrowed_view<Mixed, Nodes> { &record, &nodes };

    auto built = urd::builder<Mixed, Nodes> {};
    urd::build_from(source, built, [](const urd::index_view<Leaf, Nodes>& leaf) { return urd::index<Leaf>(leaf.index().value + 10); });
    EXPECT_EQ(built.values, (urd::Store<urd::sequence<std::uint32_t>> { 10, 7, 11, 9 }));
}

// A member whose forms give different lists by reference is read as a child range referring to the form's list: a
// built form's list is not copied.
TEST(Builder, AChildRangeRefersToTheListItsFormHolds)
{
    using Built = urd::Store<urd::sequence<int>>;
    using Range = urd::detail::unified_t<const urd::Store<urd::sequence<int>, urd::flat>&, const Built&>;
    static_assert(
        std::same_as<Range, urd::child_range<int, std::ranges::ref_view<const urd::Store<urd::sequence<int>, urd::flat>>, std::ranges::ref_view<const Built>>>);
    // Forms giving one type, by value or by reference: that type.
    static_assert(std::same_as<urd::detail::unified_t<Built, const Built&>, Built>);
    const auto built = Built { 1, 2, 3 };
    {
        const auto counted = urd::testing::Counted();
        const auto range = urd::detail::unify<Range>(built);
        EXPECT_EQ(range[2], 3);
    }
    EXPECT_EQ(urd::testing::counts().allocations, 0);
}

// A record's flat list of move-only records (a record holding its records in place) is cloned element by element.
TEST(Builder, AFlatListOfMoveOnlyRecordsIsCloned)
{
    static_assert(!urd::CopiedAsIs<urd::Store<urd::sequence<urd::data<Node>>, urd::flat>>);
    auto rest = urd::Store<urd::sequence<urd::index<Leaf>>, urd::flat> {};
    rest.push_back(urd::index<Leaf>(2));
    auto nodes = urd::Store<urd::sequence<urd::data<Node>>, urd::flat> {};
    nodes.emplace_back(urd::index<Leaf>(1), std::move(rest), 3);
    const auto copy = urd::clone(nodes);
    ASSERT_EQ(copy.size(), 1U);
    EXPECT_EQ(copy[0].first, nodes[0].first);
    EXPECT_TRUE(copy[0].rest == nodes[0].rest);
    EXPECT_EQ(copy[0].depth, 3);
}

// An owning view hands its record out (release): the record to keep or fill without the view.
TEST(Builder, AnOwningViewReleasesItsRecord)
{
    auto view = urd::owning_view<Leaf, Nodes, urd::data<Leaf>>(urd::data<Leaf>(7), nullptr);
    const auto record = std::move(view).release();
    EXPECT_EQ(record.weight, 7);
}
