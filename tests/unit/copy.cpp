// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// urd::copy (urd/elements/copy.hpp): a record of one layer written into another. A layer sees itself and the layers
// it lies over (their keys name the same records in it), so their records are its own already; a record of any other
// layer (a sibling) is copied, its children first, into the target.
#include "urd/elements/copy.hpp"

#include "urd/elements/child.hpp"
#include "urd/elements/children.hpp"
#include "urd/elements/flat_containers.hpp"
#include "urd/elements/pack.hpp"
#include "urd/elements/view.hpp"
#include "urd/repr/sequences/flat_sequence.hpp"
#include "urd/repr/slots/slots.hpp"
#include "urd/store.hpp"

#include <concepts>
#include <cstdint>
#include <gtest/gtest.h>
#include <span>
#include <type_traits>
#include <urd/repr/sequences/sequence.hpp>
#include <utility>
#include <variant>
#include <vector>

namespace
{
struct Leaf
{
    using storage = urd::interned;
};

struct Bundle
{
    using storage = urd::interned;
};

/// A label: a tag that names no stored record, held by its key.
struct Mark
{
};
class Layer;
}  // namespace

template<>
struct urd::resolution<urd::index<Mark>>
{
    static constexpr bool identity = true;

    template<typename C>
    static const urd::index<Mark>& of(const urd::index<Mark>& label, const C& /*context*/) noexcept
    { return label; }  // NOLINT(bugprone-return-const-ref-from-parameter)

    template<std::same_as<urd::index<Mark>> R>
    static urd::index<Mark> stored(const R& label) noexcept
    { return label; }
};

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

    using fields = urd::Fields<urd::field<"weight", &data::weight>>;

    [[nodiscard]] urd::key<Leaf> key() const noexcept { return urd::key<Leaf>(index); }
};

template<>
struct urd::data<Bundle>
{
    urd::key<Bundle> index;
    urd::index<Leaf> first;
    urd::Store<urd::sequence<urd::index<Leaf>>, urd::flat> rest;
    int depth = 0;
    urd::index<Mark> mark;

    data() = default;

    data(urd::index<Leaf> first_, urd::Store<urd::sequence<urd::index<Leaf>>, urd::flat> rest_, int depth_, urd::index<Mark> mark_) :
        index(),
        first(first_),
        rest(std::move(rest_)),
        depth(depth_),
        mark(mark_)
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    using fields =
        urd::Fields<urd::field<"first", &data::first>, urd::field<"rest", &data::rest>, urd::field<"depth", &data::depth>, urd::field<"mark", &data::mark>>;

    [[nodiscard]] urd::key<Bundle> key() const noexcept { return urd::key<Bundle>(index); }
};

template<>
struct urd::builder<Leaf, Layer>
{
    urd::key<Leaf> index;
    int weight {};

    using fields = urd::Fields<urd::field<"weight", &builder::weight>>;
};

template<>
struct urd::builder<Bundle, Layer>
{
    urd::key<Bundle> index;
    urd::child<Leaf, Layer> first;
    urd::Store<urd::sequence<urd::child<Leaf, Layer>>> rest;
    int depth {};
    urd::key<Mark> mark;

    using fields = urd::Fields<urd::field<"first", &builder::first>,
                               urd::field<"rest", &builder::rest>,
                               urd::field<"depth", &builder::depth>,
                               urd::field<"mark", &builder::mark>>;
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
struct urd::view_mixin<Bundle, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) first() const { return self().template member<&urd::record_of<V>::first>(); }

    [[nodiscard]] decltype(auto) rest() const { return self().template member<&urd::record_of<V>::rest>(); }

    [[nodiscard]] decltype(auto) depth() const { return self().template member<&urd::record_of<V>::depth>(); }

    [[nodiscard]] decltype(auto) mark() const { return self().template member<&urd::record_of<V>::mark>(); }
};

namespace
{
/// A layer of leaves and nodes over a parent's (their indices continue the parent's): the context of its views, which
/// sees itself and the layers it lies over.
class Layer
{
public:
    explicit Layer(const Layer* parent = nullptr) :
        m_parent(parent),
        m_leaf_base(parent == nullptr ? 0 : parent->m_leaf_base + parent->m_leaves.size()),
        m_node_base(parent == nullptr ? 0 : parent->m_node_base + parent->m_nodes.size())
    {
    }

    [[nodiscard]] bool sees(const Layer& source) const noexcept
    {
        for (const Layer* layer = this; layer != nullptr; layer = layer->m_parent)
            if (layer == &source)
                return true;
        return false;
    }

    /// Whether every record of kind T that `source` can name is one this layer sees: no layer of `source`'s chain
    /// below the first this layer sees holds one of its own.
    template<typename T>
    [[nodiscard]] bool sees_all(const Layer& source) const noexcept
    {
        for (const Layer* layer = &source; layer != nullptr && !sees(*layer); layer = layer->m_parent)
        {
            if (layer->own_size<T>() != 0)
                return false;
        }
        return true;
    }

    const urd::data<Leaf>& operator[](urd::index<Leaf> at) const
    {
        const auto& layer = leaf_owner(at);
        return layer.m_leaves[at.value - layer.m_leaf_base];
    }

    const urd::data<Bundle>& operator[](urd::index<Bundle> at) const
    {
        const auto& layer = node_owner(at);
        return layer.m_nodes[at.value - layer.m_node_base];
    }

    [[nodiscard]] urd::index_view<Leaf, Layer> view(urd::index<Leaf> at) const { return { at, &leaf_owner(at) }; }

    [[nodiscard]] urd::index_view<Bundle, Layer> view(urd::index<Bundle> at) const { return { at, &node_owner(at) }; }

    template<typename Storage>
    std::pair<urd::index_view<Leaf, Layer>, bool> insert(const urd::builder<Leaf, Layer>& built, Storage& /*storage*/)
    {
        for (const Layer* layer = this; layer != nullptr; layer = layer->m_parent)
            for (const auto& leaf : layer->m_leaves)
                if (leaf.weight == built.weight)
                    return { view(leaf.index), false };
        auto& leaf = m_leaves.emplace_back();
        leaf.index = urd::index<Leaf>(static_cast<std::uint32_t>(m_leaf_base + m_leaves.size() - 1));
        leaf.weight = built.weight;
        return { view(leaf.index), true };
    }

    template<typename Storage>
    std::pair<urd::index_view<Bundle, Layer>, bool> insert(const urd::builder<Bundle, Layer>& built, Storage& /*storage*/)
    {
        auto& node = m_nodes.emplace_back();
        node.index = urd::index<Bundle>(static_cast<std::uint32_t>(m_node_base + m_nodes.size() - 1));
        node.first = std::get<0>(built.first);
        for (const auto& leaf : built.rest)
            node.rest.push_back(std::get<0>(leaf));
        node.depth = built.depth;
        node.mark = built.mark;
        return { view(node.index), true };
    }

    [[nodiscard]] std::size_t num_leaves() const noexcept { return m_leaves.size(); }

    [[nodiscard]] std::size_t num_nodes() const noexcept { return m_nodes.size(); }

private:
    template<typename T>
    [[nodiscard]] std::size_t own_size() const noexcept
    {
        if constexpr (std::same_as<T, Leaf>)
            return m_leaves.size();
        else
            return m_nodes.size();
    }

    [[nodiscard]] const Layer& leaf_owner(urd::index<Leaf> at) const
    { return at.value >= m_leaf_base || m_parent == nullptr ? *this : m_parent->leaf_owner(at); }

    [[nodiscard]] const Layer& node_owner(urd::index<Bundle> at) const
    { return at.value >= m_node_base || m_parent == nullptr ? *this : m_parent->node_owner(at); }

    const Layer* m_parent;
    std::size_t m_leaf_base;
    std::size_t m_node_base;
    std::vector<urd::data<Leaf>> m_leaves;
    std::vector<urd::data<Bundle>> m_nodes;
};

/// The builders a copy draws.
struct Storage
{
    urd::Store<urd::slots<urd::builder<Leaf, Layer>>> leaves;
    urd::Store<urd::slots<urd::builder<Bundle, Layer>>> nodes;

    template<typename T>
    auto checkout()
    {
        if constexpr (std::same_as<T, Leaf>)
            return leaves.make_handle();
        else
            return nodes.make_handle();
    }
};

static_assert(urd::Sees<Layer>);
static_assert(!urd::Sees<Storage>);
static_assert(urd::SeesAll<Layer, Leaf> && !urd::SeesAll<Storage, Leaf>);
static_assert(std::same_as<urd::view_context_t<urd::index_view<Leaf, Layer>>, Layer>);  // the context a view reads through
static_assert(std::same_as<urd::view_context_t<const urd::borrowed_view<Bundle, Layer>&>, Layer>);

urd::index<Leaf> leaf_in(Layer& layer, Storage& storage, int weight)
{
    auto built = storage.checkout<Leaf>();
    built->weight = weight;
    return layer.insert(*built, storage).first.index();
}

/// A node of `layer` over leaves `first` and `rest`.
urd::index<Bundle> bundle_in(Layer& layer, Storage& storage, urd::index<Leaf> first, urd::index<Leaf> rest)
{
    auto built = storage.checkout<Bundle>();
    built->first = first;
    built->rest.emplace_back(rest);
    built->depth = 2;
    built->mark = urd::key<Mark>(5);
    return layer.insert(*built, storage).first.index();
}
}  // namespace

TEST(Copy, ARecordOfALayerItSeesIsItsOwn)
{
    auto storage = Storage {};
    auto root = Layer();
    const auto shared = leaf_in(root, storage, 1);
    const auto node = bundle_in(root, storage, shared, shared);
    auto layer = Layer(&root);

    EXPECT_TRUE(layer.sees(root));
    EXPECT_FALSE(root.sees(layer));
    EXPECT_EQ(urd::copy(root.view(node), layer, storage), node);
    EXPECT_EQ(urd::copy(layer.view(node), root, storage), node);  // a view of a record is its owner's
    EXPECT_EQ(layer.num_nodes(), 0U);
}

TEST(Copy, ARecordOfASiblingIsCopiedChildrenFirst)
{
    auto storage = Storage {};
    auto root = Layer();
    const auto shared = leaf_in(root, storage, 1);
    auto source = Layer(&root);
    auto target = Layer(&root);
    const auto own = leaf_in(source, storage, 7);
    const auto node = bundle_in(source, storage, own, shared);

    EXPECT_FALSE(target.sees(source));
    EXPECT_FALSE(target.sees_all<Leaf>(source));  // its own leaf is one the target does not see
    EXPECT_TRUE(target.sees_all<Leaf>(root));
    const auto copied = urd::copy(source.view(node), target, storage);
    EXPECT_EQ(target.num_nodes(), 1U);
    EXPECT_EQ(target.num_leaves(), 1U);  // its own leaf copied, the shared one seen
    EXPECT_EQ(target[copied].rest[0], shared);
    EXPECT_EQ(target.view(target[copied].first).weight(), 7);
    EXPECT_EQ(target[copied].depth, 2);
    EXPECT_EQ(target[copied].mark, urd::index<Mark>(5));  // a label's key, as it is
}

TEST(Copy, ChildrenAreBuiltFromTheirRecordsAndInternedBack)
{
    auto storage = Storage {};
    auto source = Layer();
    auto target = Layer();
    auto leaves = urd::Store<urd::sequence<urd::child<Leaf, Layer>>> {};
    leaves.emplace_back(leaf_in(source, storage, 3));
    leaves.emplace_back(leaf_in(source, storage, 5));

    // Built from the source's records, then interned into the target: each child its key there.
    urd::build_children(std::span(leaves), source, storage);
    EXPECT_EQ(urd::built(leaves[1]).weight, 5);
    EXPECT_THROW(static_cast<void>(urd::held_key(leaves[0])), std::bad_variant_access);
    urd::intern_children(std::span(leaves), target, storage);
    EXPECT_EQ(target.num_leaves(), 2U);
    EXPECT_EQ(target.view(urd::held_key(leaves[1])).weight(), 5);
    EXPECT_THROW(static_cast<void>(urd::built(leaves[0])), std::bad_variant_access);
}
