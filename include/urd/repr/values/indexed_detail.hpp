// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/repr/values/indexed_fwd.hpp"
#include "urd/access.hpp"
#include "urd/elements/equal_to.hpp"
#include "urd/elements/hash.hpp"
#include "urd/elements/prehashed.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/memory.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/containers/bit_rows.hpp"
#include "urd/repr/containers/schema_rows.hpp"
#include "urd/repr/containers/segmented_vector.hpp"
#include "urd/repr/containers/segmented_vector_detail.hpp"
#include "urd/repr/containers/spin_mutex.hpp"
#include "urd/repr/core/gtl_memory.hpp"
#include "urd/repr/core/gtl_spin_lock.hpp"
#include "urd/traits.hpp"
#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

namespace urd::detail
{
struct indexed_access;
}  // namespace urd::detail

namespace urd::repr
{
namespace detail
{

/// How an indexed set's table is searched: the hash of a key, and whether a stored element equals a key. An element is
/// its own key (element_keys); a row is looked up by any range of its elements, as it is (row_keys).
template<typename T>
struct element_keys
{
    template<typename K>
    [[nodiscard]] static hash_t hash(const K& key)
    { return Hash<T> {}(key); }

    template<typename S, typename K>
    [[nodiscard]] static bool equal(const S& stored, const K& key)
    { return EqualTo<T> {}(stored, key); }
};

struct row_keys
{
    template<typename K>
    [[nodiscard]] static hash_t hash(const K& key)
    { return hash_range(key); }

    template<typename S, typename K>
    [[nodiscard]] static bool equal(const S& stored, const K& key)
    { return equal_elements(stored, key); }
};

/// How an indexed set's table of positions is held and searched. One thread: gtl's table, searched, and where the key is
/// new, appended to.
template<typename Position, typename Hash, typename Equal>
struct single_table
{
    using type = gtl::flat_hash_set<Position, Hash, Equal>;
    using mutex = NoLock;
    using index = decltype(Position::value);

    /// The position `key` is held at, or none.
    template<typename K>
    [[nodiscard]] static std::optional<index> find(const type& positions, const prehashed<K>& key)
    {
        const auto found = positions.find(key);
        return found == positions.end() ? std::nullopt : std::optional<index>(found->value);
    }

    /// One thread: a frozen table is read as any.
    template<typename K>
    [[nodiscard]] static std::optional<index> find(const type& positions, const prehashed<K>& key, FrozenRead /*read*/)
    { return find(positions, key); }

    /// The position of `key`, and whether it is new: then `append()` stored its element and gave the position, which
    /// enters the table with the key's hash (gtl takes it as its own hash() gives it: for a prehashed key, the hash it
    /// carries).
    template<typename K, typename Append>
    static std::pair<index, bool> find_or_insert(type& positions, mutex& /*writer*/, const prehashed<K>& key, Append append, SharedWrite /*write*/)
    {
        if (const auto found = find(positions, key))
            return { *found, false };
        const auto position = append();
        positions.emplace_with_hash(positions.hash(key), Position { position });
        return { position, true };
    }

    /// One thread: an exclusive insert is any.
    template<typename K, typename Append>
    static std::pair<index, bool> find_or_insert(type& positions, mutex& writer, const prehashed<K>& key, Append append, ExclusiveWrite /*write*/)
    { return find_or_insert(positions, writer, key, std::move(append), SharedWrite {}); }
};

/// Threads share the set: gtl's sharded table, its 2^7 shards each under a shared spin lock (yggdrasil's interners
/// benchmarked this against boost's concurrent table and std::shared_mutex: faster lookups and inserts). A lookup takes
/// the key's shard shared. A new key takes it exclusively, searched once, and appends under the writer lock (a spin
/// lock: the section is an append), so positions stay 0..n-1; the shard's readers wait for the append.
template<typename Position, typename Hash, typename Equal>
struct shared_table
{
    static constexpr std::size_t shard_bits = 7;  ///< 2^7 shards
    using type = gtl::parallel_flat_hash_set<Position, Hash, Equal, std::allocator<Position>, shard_bits, SpinSharedMutex>;
    using mutex = SpinMutex;
    using index = decltype(Position::value);

    template<typename K>
    [[nodiscard]] static std::optional<index> find(const type& positions, const prehashed<K>& key)
    {
        // The shard of the key's hash, searched with that hash: what gtl's if_contains does, without hashing the key again
        // for the shard and again for the search.
        const auto hash = positions.hash(key);
        auto found = std::optional<index>();
        positions.with_submap(positions.subidx(hash),
                              [&](const auto& shard)
                              {
                                  if (const auto it = shard.find(key, hash); it != shard.end())
                                      found = it->value;
                              });
        return found;
    }

    /// The position `key` is held at in a table no thread changes while it is read (FrozenRead): its shard searched
    /// without the shard's lock.
    template<typename K>
    [[nodiscard]] static std::optional<index> find(const type& positions, const prehashed<K>& key, FrozenRead /*read*/)
    {
        const auto hash = positions.hash(key);
        const auto& shard = positions.get_inner(positions.subidx(hash)).set_;
        if (const auto it = shard.find(key, hash); it != shard.end())
            return it->value;
        return std::nullopt;
    }

    template<typename K, typename Append>
    static std::pair<index, bool> find_or_insert(type& positions, mutex& writer, const prehashed<K>& key, Append append, SharedWrite /*write*/)
    {
        // Most inserts find their element: looked up first, under the shard's shared lock only.
        if (const auto found = find(positions, key))
            return { *found, false };
        auto position = index {};
        auto inserted = false;
        positions.lazy_emplace_l(
            key,
            [&position](const Position& existing) { position = existing.value; },
            [&](const auto& construct)
            {
                {
                    const auto lock = std::scoped_lock(writer);
                    position = append();
                }
                construct(Position { position });
                inserted = true;
            });
        return { position, inserted };
    }

    /// The position of `key`, appended where it is new, by the one thread that uses the table meanwhile (ExclusiveWrite):
    /// its shard searched and written without the shard's lock, the append without the writer lock.
    template<typename K, typename Append>
    static std::pair<index, bool> find_or_insert(type& positions, mutex& /*writer*/, const prehashed<K>& key, Append append, ExclusiveWrite /*write*/)
    {
        if (const auto found = find(positions, key, FrozenRead {}))
            return { *found, false };
        const auto hash = positions.hash(key);
        const auto position = append();
        positions.get_inner(positions.subidx(hash)).set_.emplace_with_hash(hash, Position { position });
        return { position, true };
    }
};

/// Moves the last element into `position` and drops the last: a storage's own swap_erase, or a vector's.
/// Whether a storage moves its last element into a position itself (swap_erase(position)).
template<typename Elements>
concept SwapErasing = requires(Elements& elements, std::size_t position) { elements.swap_erase(position); };

template<SwapErasing Elements>
void swap_erase(Elements& elements, std::size_t position)
{ elements.swap_erase(position); }

template<typename T, typename Allocator>
void swap_erase(std::vector<T, Allocator>& elements, std::size_t position)
{
    if (position + 1 != elements.size())
        elements[position] = std::move(elements.back());
    elements.pop_back();
}

/// What a row storage is built with (its codec's parameter: a bit width, column widths); nothing (std::monostate) elsewhere.
template<typename Storage>
struct parameter_of
{
    using type = std::monostate;
};

/// Whether a storage names the parameter it was built with (parameter).
template<typename Storage>
concept NamesParameter = requires { typename Storage::parameter; };

template<NamesParameter Storage>
struct parameter_of<Storage>
{
    using type = typename Storage::parameter;
};

/// A row a set of rows takes besides a T: any range of what its stored rows (Stored) hold (a span, a stored row, decoded
/// values).
template<typename R, typename Stored>
concept row_of =
    std::ranges::input_range<R> && std::ranges::input_range<Stored> && std::same_as<std::ranges::range_value_t<R>, std::ranges::range_value_t<Stored>>;

/// A row, or a row with its hash (prehashed<R>): what a set of rows is looked up by besides a T.
template<typename X, typename Stored>
concept row_input = row_of<X, Stored> || (is_prehashed<X> && row_of<std::remove_cvref_t<decltype(std::declval<const X&>().key)>, Stored>);

}  // namespace detail
}  // namespace urd::repr

namespace urd::detail
{

/// What the interners and pools that hold an indexed set reach of it beyond a Store's interface: the parameter its rows
/// are stored by, an element by position and its position, an insert that builds the element from its position, and an
/// erase that moves the last element into the gap. The members are the set's own, private; this accessor is the one way to them.
struct indexed_access
{
    template<typename Set>
    [[nodiscard]] static decltype(auto) built_with(const Set& set)
    { return set.built_with(); }

    template<typename Set, typename Key>
    [[nodiscard]] static auto position(const Set& set, const Key& key)
    { return set.position(key); }

    /// The position of `key`, read under the set's read locks where threads share it.
    template<typename Set, typename Key>
    [[nodiscard]] static auto position(const Set& set, const Key& key, SharedRead /*read*/)
    { return set.position(key); }

    /// The position of `key` in a set no thread changes while it is read: without its read locks.
    template<typename Set, typename Key>
    [[nodiscard]] static auto position(const Set& set, const Key& key, FrozenRead read)
    { return set.position(key, read); }

    template<typename Set, typename Key, typename Factory>
    static auto insert_with(Set& set, const Key& key, Factory make)
    { return set.insert_with(key, std::move(make)); }

    template<typename Set, typename Position>
    static void swap_erase(Set& set, Position position)
    { set.swap_erase(position); }

    /// The element at `position`, or a row's span.
    template<typename Set>
    [[nodiscard]] static decltype(auto) element(const Set& set, std::size_t position)
    { return set[position]; }
};

}  // namespace urd::detail

namespace urd::detail
{

template<typename S>
struct representation_of<indexed_set_decl, S>
{
    using type = repr::IndexedSet<typename S::element_type>;
};

template<typename S>
struct representation_of<stable_indexed_set_decl, S>
{
    using type = repr::StableIndexedSet<typename S::element_type>;
};

template<typename S>
struct representation_of<concurrent_indexed_set_decl, S>
{
    using type = repr::ConcurrentIndexedSet<typename S::element_type>;
};

}  // namespace urd::detail
