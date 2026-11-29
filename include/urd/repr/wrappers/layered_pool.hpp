// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// A pool over a parent pool: its own rows, numbered after the parent's.

#include "urd/access.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/index.hpp"
#include "urd/elements/prehashed.hpp"
#include "urd/memory.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/pools/pools_fwd.hpp"
#include "urd/repr/records/records_fwd.hpp"
#include "urd/repr/slots/slots_fwd.hpp"
#include "urd/repr/wrappers/layered_fwd.hpp"
#include "urd/traits.hpp"

#include <algorithm>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace urd::testing
{
struct inspect;
}  // namespace urd::testing

namespace urd::repr
{

namespace detail
{

template<typename R>
struct write_of
{
    using type = void;
};

template<typename R>
concept NamesWriteType = requires { typename R::write_type; };

template<NamesWriteType R>
struct write_of<R>
{
    using type = typename R::write_type;
};

template<typename R>
struct row_builder_of
{
    using type = void;
};

template<NamesRowBuilder R>
struct row_builder_of<R>
{
    using type = typename R::row_builder_type;
};

}  // namespace detail

namespace detail
{
/// Whether a pool R was built with a bit width (width()).
template<typename R>
concept HasWidth = requires(const R& pool) { pool.width(); };

/// Whether a pool R was built with column widths (column_widths()).
template<typename R>
concept HasColumnWidths = requires(const R& pool) { pool.column_widths(); };

/// Whether a pool R inserts and finds a row by its hashed elements (prehashed<Elements>).
template<typename R, typename Elements>
concept InsertsPrehashed = requires(R& pool, const prehashed<Elements>& key) { pool.insert(key); };

template<typename R, typename Elements>
concept FindsPrehashed = requires(const R& pool, const prehashed<Elements>& key) { pool.find(key); };

/// Whether a pool R inserts a row with its hash by the one thread that uses it (insert(key, exclusive_write)).
template<typename R, typename Elements>
concept InsertsExclusive = requires(R& pool, const prehashed<Elements>& key) { pool.insert(key, exclusive_write); };

/// Whether a pool R finds `key` without read locks (find(key, frozen_read)), as a parent layer is read.
template<typename R, typename K>
concept ReadsFrozen = requires(const R& pool, const K& key) { pool.find(key, frozen_read); };

/// Whether a pool R inserts a row as another row with some of its elements written (insert(base, writes)).
template<typename R, typename Handle, typename Write>
concept InsertsWrites = requires(R& pool, Handle base, std::span<const Write> writes) { pool.insert(base, writes); };
}  // namespace detail

/// A pool over a parent pool it neither owns nor changes: a layer. Indices continue after the parent's size at the
/// branch, so an index means the same in every layer below it; a lookup answers from this layer, then from the
/// parent's chain; an insert finds its record anywhere in the chain before adding it here. The parent must outlive
/// the layer and not grow after the branch (asserted). Over a pool of records (handles, unique, flat) or of rows.
template<typename R>
class LayeredPool
{
    using T = typename R::value_type;
    /// Row pools take writes to rows; record pools take records.
    static constexpr bool row_pool = requires { typename R::write_type; };
    /// A row's element; a record pool has none, and its row members are never instantiated.
    using element = std::ranges::range_value_t<std::conditional_t<row_pool, T, std::vector<std::monostate>>>;

public:
    using value_type = T;
    /// The parent pool's handle: its index, of T or the one its request names (urd::pool<V, H>).
    using handle_type = typename R::handle_type;
    using write_type = typename detail::write_of<R>::type;
    using row_builder_type = typename detail::row_builder_of<R>::type;
    using size_type = std::size_t;

    LayeredPool() = default;

    /// A root whose own pool is built from `args` (a bit row interner from its urd::bit_width, a schema row interner
    /// from its urd::column_widths).
    template<typename... Args>
        requires(sizeof...(Args) > 0 && std::constructible_from<R, Args...>)
    explicit LayeredPool(Args&&... args) : m_own(std::forward<Args>(args)...)
    {
    }

    /// Answers from `parent` too, from now on, with indices continuing after its size; nullptr makes it a root. Only
    /// while this layer holds nothing of its own.
    void layer_over(const LayeredPool* parent)
    {
        assert(m_own.size() == 0 && "urd::repr::LayeredPool: a layer branches before it holds anything");
        m_parent = parent;
        m_base = parent == nullptr ? 0 : static_cast<std::uint32_t>(parent->size());
    }

private:
    // Read by tests (urd::testing::inspect), not by a Store.
    friend struct urd::testing::inspect;

    [[nodiscard]] const LayeredPool* parent() const noexcept { return m_parent; }

public:
    /// Where this layer's own indices start: the parent's size at the branch.
    [[nodiscard]] size_type base() const noexcept { return m_base; }

private:
    // Read by its own inserts.
    /// Whether the parent grew after the branch, which it must not (an insert of a new element throws std::logic_error).
    [[nodiscard]] bool parent_grew() const noexcept { return m_parent != nullptr && m_parent->size() > m_base; }

public:
    // NOLINTNEXTLINE(bugprone-exception-escape): the own pool counts an indexed set's elements; an empty set's shared storage is made without allocating
    [[nodiscard]] size_type size() const noexcept { return m_base + m_own.size(); }

    /// The bit width its own pool was built with (urd::bit).
    [[nodiscard]] urd::bit_width width() const noexcept
        requires detail::HasWidth<R>
    { return m_own.width(); }

    /// The column widths its own pool was built with (urd::by_column_widths).
    [[nodiscard]] const urd::column_widths& column_widths() const noexcept
        requires detail::HasColumnWidths<R>
    { return m_own.column_widths(); }

    [[nodiscard]] bool empty() const noexcept { return size() == 0; }

    // Records. A record is hashed once (urd::prehash) and found by that hash in every layer of the chain.

    std::pair<handle_type, bool> insert(const T& record)
        requires(!row_pool)
    { return insert(prehash(record)); }

    std::pair<handle_type, bool> insert(const prehashed<T>& key)
        requires(!row_pool)
    {
        return insert(key, [&key](handle_type) -> const T& { return key.key; });
    }

    /// Handed over: moved in where it is new to the chain; one already held leaves `record` as it was.
    std::pair<handle_type, bool> insert(T&& record)
        requires(!row_pool)
    {
        const auto key = prehash(record);
        return insert(key, [&record](handle_type) -> T&& { return std::move(record); });
    }

    template<std::invocable<handle_type> Factory>
    std::pair<handle_type, bool> insert(const T& key, Factory make)
        requires(!row_pool)
    { return insert(prehash(key), std::move(make)); }

    template<std::invocable<handle_type> Factory>
    std::pair<handle_type, bool> insert(const prehashed<T>& key, Factory make)
        requires(!row_pool)
    {
        if (const auto at = find(key); !is_none(at))
            return { at, false };
        if (parent_grew())
            throw std::logic_error("urd::repr::LayeredPool: the parent grew after the branch");
        const auto [local_at, inserted] = m_own.insert(key, [this, &make](handle_type at) -> decltype(auto) { return make(global(at)); });
        return { global(local_at), inserted };
    }

    [[nodiscard]] handle_type find(const T& record) const
        requires(!row_pool)
    { return find(prehash(record)); }

    [[nodiscard]] handle_type find(const prehashed<T>& key) const
        requires(!row_pool)
    { return find_in_chain(key); }

    [[nodiscard]] bool contains(const T& record) const
        requires(!row_pool)
    { return !is_none(find(record)); }

    [[nodiscard]] bool contains(const prehashed<T>& key) const
        requires(!row_pool)
    { return !is_none(find(key)); }

    [[nodiscard]] const T& operator[](handle_type at) const
        requires(!row_pool)
    {
        const auto& layer = owner(at);
        return layer.m_own[layer.local(at)];
    }

    // Rows.

    /// The handle, and whether the row was stored now: in this layer, as no layer of the chain held it.
    template<std::ranges::input_range Elements>
    std::pair<handle_type, bool> insert(const Elements& elements)
        requires row_pool
    { return insert_row(elements, SharedWrite {}); }

    /// By a row with its hash (urd::prehashed: the hash urd::hash_range gives its elements), where the parent pool
    /// takes one: hashed once for the whole chain, where a row given as it is is hashed again in every layer.
    template<typename Elements>
        requires row_pool && detail::InsertsPrehashed<R, Elements>
    std::pair<handle_type, bool> insert(const prehashed<Elements>& key)
    { return insert_row(key, SharedWrite {}); }

    /// The same, by the one thread that uses this layer meanwhile (ExclusiveWrite): this layer read and written without
    /// its locks, its parents without their read locks.
    template<typename Elements>
        requires row_pool && detail::InsertsExclusive<R, Elements>
    std::pair<handle_type, bool> insert(const prehashed<Elements>& key, ExclusiveWrite write)
    { return insert_row(key, write); }

    /// The row `base` with `writes` applied, stored here where new.
    std::pair<handle_type, bool> insert(handle_type base, std::span<const write_type> writes)
        requires row_pool && detail::InsertsWrites<R, handle_type, write_type>
    {
        auto row = elements_of(base);
        for (const auto& write : writes)
            row.at(write.position) = write.value;
        return insert(row);
    }

    /// The row `base` with `added` put in and `removed` taken out, stored here where new.
    std::pair<handle_type, bool> insert(handle_type base, std::span<const element> added, std::span<const element> removed)
        requires row_pool
    {
        auto row = elements_of(base);
        row.insert(row.end(), added.begin(), added.end());
        std::erase_if(row, [&removed](const element& each) { return std::ranges::find(removed, each) != removed.end(); });
        return insert(row);
    }

    template<std::ranges::input_range Elements>
    [[nodiscard]] handle_type find(const Elements& elements) const
        requires row_pool
    { return find_in_chain(elements); }

    template<typename Elements>
        requires row_pool && detail::FindsPrehashed<R, Elements>
    [[nodiscard]] handle_type find(const prehashed<Elements>& key) const
    { return find_in_chain(key); }

    [[nodiscard]] bool contains(handle_type at, const element& value) const
        requires row_pool
    {
        const auto& layer = owner(at);
        return layer.m_own.contains(layer.local(at), value);
    }

    [[nodiscard]] auto at(handle_type handle) const
        requires row_pool
    {
        const auto& layer = owner(handle);
        return layer.m_own.at(layer.local(handle));
    }

    [[nodiscard]] T get(handle_type at) const
        requires row_pool
    {
        const auto& layer = owner(at);
        return layer.m_own.get(layer.local(at));
    }

    [[nodiscard]] size_type row_size(handle_type at) const
        requires row_pool
    {
        const auto& layer = owner(at);
        return layer.m_own.row_size(layer.local(at));
    }

    void copy(handle_type at, std::span<element> out) const
        requires row_pool
    {
        const auto& layer = owner(at);
        layer.m_own.copy(layer.local(at), out);
    }

    /// Forgets this layer's own elements; the parent's stay, and the indices start again after them.
    void clear()
    {
        m_own.clear();
        m_base = m_parent == nullptr ? 0 : static_cast<std::uint32_t>(m_parent->size());
    }

private:
    /// The handle of `key` (a record or row, or it prehashed) in the nearest layer of the chain that holds it, or none.
    /// This layer is read as any (threads may insert into it); its parents, which must not change while layered over,
    /// without their read locks (FrozenRead).
    template<typename K>
    [[nodiscard]] handle_type find_in_chain(const K& key) const
    {
        if (const auto at = m_own.find(key); !is_none(at))
            return global(at);
        return find_in_parents(key);
    }

    /// The handle of `key` in the nearest parent layer that holds it, or none: read without their read locks.
    template<typename K>
    [[nodiscard]] handle_type find_in_parents(const K& key) const
    {
        for (const auto* layer = m_parent; layer != nullptr; layer = layer->m_parent)
            if (const auto at = layer->find_frozen(key); !is_none(at))
                return layer->global(at);
        return handle_type();
    }

    /// The handle of `key` in this layer's own elements, without read locks: by its pool's frozen read (ReadsFrozen: the
    /// interners of rows and records); a pool without one is read by its ordinary lookup.
    template<typename K>
    [[nodiscard]] handle_type find_frozen(const K& key) const
    {
        if constexpr (detail::ReadsFrozen<R, K>)
            return m_own.find(key, frozen_read);
        else
            return m_own.find(key);
    }

    /// The row `key` (its elements, or them prehashed) found in the chain, else stored here: this layer read and written
    /// as `write` says (SharedWrite: under its locks; ExclusiveWrite: without them), its parents without their read locks.
    template<typename K, typename Write>
    std::pair<handle_type, bool> insert_row(const K& key, Write write)
    {
        if (const auto at = find_own(key, write); !is_none(at))
            return { global(at), false };
        if (const auto at = find_in_parents(key); !is_none(at))
            return { at, false };
        if (parent_grew())
            throw std::logic_error("urd::repr::LayeredPool: the parent grew after the branch");
        const auto [own, stored] = insert_own(key, write);
        return { global(own), stored };
    }

    /// This layer's own handle of `key`: read under its locks where threads share it.
    template<typename K>
    [[nodiscard]] handle_type find_own(const K& key, SharedWrite /*write*/) const
    { return m_own.find(key); }

    /// By the one thread that uses the layer: without its locks.
    template<typename K>
    [[nodiscard]] handle_type find_own(const K& key, ExclusiveWrite /*write*/) const
    { return find_frozen(key); }

    template<typename K>
    std::pair<handle_type, bool> insert_own(const K& key, SharedWrite /*write*/)
    { return m_own.insert(key); }

    template<typename K>
    std::pair<handle_type, bool> insert_own(const K& key, ExclusiveWrite write)
    { return m_own.insert(key, write); }

    /// The layer that holds `at`: this one, or the ancestor whose range it lies in.
    [[nodiscard]] const LayeredPool& owner(handle_type at) const
    {
        // handle_type is R's, so `at.value` is a dependent name: parenthesized, or Clang reads `value <` as urd::value<…>.
        const auto* layer = this;
        while ((at.value) < layer->m_base)
            layer = layer->m_parent;
        assert((at.value) < layer->size() && "urd::repr::LayeredPool: no element at this index");
        return *layer;
    }

    [[nodiscard]] handle_type global(handle_type local_at) const noexcept { return handle_type(m_base + local_at.value); }

    [[nodiscard]] handle_type local(handle_type at) const noexcept { return handle_type(at.value - m_base); }

    /// A row's elements as a vector, from whichever layer holds it.
    [[nodiscard]] std::vector<element> elements_of(handle_type at) const
        requires row_pool
    {
        auto out = std::vector<element>(row_size(at));
        copy(at, out);
        return out;
    }

    R m_own;
    const LayeredPool* m_parent = nullptr;
    std::uint32_t m_base = 0;

public:
    /// The members it owns memory through (urd::memory_of).
    static constexpr auto memory_members() noexcept { return Members<&LayeredPool::m_own> {}; }
};

}  // namespace urd::repr

namespace urd
{

template<>
struct include<"urd/repr/wrappers/layered_pool.hpp">
{
};

}  // namespace urd

namespace urd::detail
{

/// Over its part's container for the request.
template<typename Part, typename S>
struct representation_of<layered_decl<Part, true>, S>
{
    using type = repr::LayeredPool<typename representation_of<Part, S>::type>;
};

}  // namespace urd::detail
