// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/config.hpp"
#include "urd/cost.hpp"
#include "urd/elements/equal_to.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/store/types.hpp"

#include <concepts>
#include <optional>
#include <type_traits>
#include <utility>

namespace urd::detail::facet
{

/// A map with unique keys: its values, by key. Values change only through these: iterating gives const elements,
/// as some representations' iterators would let a key be overwritten. Changing members need a Store that may
/// change; adding ones a Store that grows.
template<typename Derived, typename R, typename S>
class values_by_key
{
    using map_key = typename S::key_type;
    using iterator_type = typename iterator_types<R, S>::iterator;

public:
    /// What a key maps to.
    using mapped_type = typename S::mapped_type;

    [[nodiscard]] const mapped_type& at(const map_key& key) const { return representation().at(key); }

    [[nodiscard]] mapped_type& at(const map_key& key)
        requires store_types<S>::changeable
    { return representation().at(key); }

    // A key that is stored (where it is new) is moved in by the && forms, copied in by the const& ones: those only of a
    // copyable key, deleted for a move-only one (urd::detail::denied).
    /// The value for `key`, inserted as a default first where there is none.
    mapped_type& operator[](const map_key& key)
        requires(grows<S> && std::default_initializable<mapped_type> && std::copy_constructible<map_key>)
    {
        representation().try_emplace(key);
        return representation().at(key);
    }

    mapped_type& operator[](const map_key& key)
        requires(grows<S> && std::default_initializable<mapped_type>
                 && denied<"operator[](const K&): the key is move-only: move it in, store[std::move(k)]", map_key>)
    URD_DENY("operator[](const K&): the key is move-only: move it in, store[std::move(k)]");

    mapped_type& operator[](map_key&& key)
        requires(grows<S> && std::default_initializable<mapped_type>)
    {
        // The key is gone into the Store: the value is found again by the key stored.
        const auto inserted = representation().try_emplace(std::move(key));
        return representation().at(inserted.first->first);
    }

    /// Inserts a value built from `args` unless `key` has one; then `args` are left as they were.
    template<typename... Args>
    std::pair<iterator_type, bool> try_emplace(const map_key& key, Args&&... args)
        requires grows<S> && std::copy_constructible<map_key>
    { return representation().try_emplace(key, std::forward<Args>(args)...); }

    template<typename... Args,
             urd::fixed_string Reason = "try_emplace(const K&, args...): the key is move-only: move it in, try_emplace(std::move(k), args...)">
    std::pair<iterator_type, bool> try_emplace(const map_key& key, Args&&... args)
        requires grows<S> && denied<Reason, map_key>
    URD_DENY("try_emplace(const K&, args...): the key is move-only: move it in, try_emplace(std::move(k), args...)");

    template<typename... Args>
    std::pair<iterator_type, bool> try_emplace(map_key&& key, Args&&... args)
        requires grows<S>
    { return representation().try_emplace(std::move(key), std::forward<Args>(args)...); }

    /// Sets the value for `key`, inserting it where there is none.
    template<typename M>
    std::pair<iterator_type, bool> insert_or_assign(const map_key& key, M&& value)
        requires grows<S> && std::copy_constructible<map_key>
    { return representation().insert_or_assign(key, std::forward<M>(value)); }

    template<typename M, urd::fixed_string Reason = "insert_or_assign(const K&, v): the key is move-only: move it in, insert_or_assign(std::move(k), v)">
    std::pair<iterator_type, bool> insert_or_assign(const map_key& key, M&& value)
        requires grows<S> && denied<Reason, map_key>
    URD_DENY("insert_or_assign(const K&, v): the key is move-only: move it in, insert_or_assign(std::move(k), v)");

    template<typename M>
    std::pair<iterator_type, bool> insert_or_assign(map_key&& key, M&& value)
        requires grows<S>
    { return representation().insert_or_assign(std::move(key), std::forward<M>(value)); }

    // update and visit: of the maps that reach a value themselves, an index map (urd::dense: the slot of a key, kept
    // across clears) and a concurrent one (urd::concurrent: under its lock).
    /// Calls update(value, held) on the value of `key`, inserting a default one first where there is none (held is then
    /// false), and returns what update returns. A map cleared by generation hands over the value it kept from before
    /// the clear, storage and all, for update to reuse. With concurrent, threads may update at once.
    template<typename Update>
        requires std::invocable<Update&, mapped_type&, bool>
    decltype(auto) update(const map_key& key, Update update)
        requires(grows<S> && std::default_initializable<mapped_type> && (has<R, urd::dense> || has<R, urd::concurrent>) && std::copy_constructible<map_key>)
    { return representation().update(key, update); }

    template<typename Update,
             urd::fixed_string Reason = "update(key, f): the key is move-only: it is copied where it is new; insert it first, try_emplace(std::move(k))">
        requires std::invocable<Update&, mapped_type&, bool>
    decltype(auto) update(const map_key& key, Update update)
        requires(grows<S> && std::default_initializable<mapped_type> && (has<R, urd::dense> || has<R, urd::concurrent>) && denied<Reason, map_key>)
    URD_DENY("update(key, f): the key is move-only: it is copied where it is new; insert it first, try_emplace(std::move(k))");

    /// f(value) where `key` has a value, else `missing`: the visit of Boost's concurrent maps, giving what f gives. With
    /// concurrent, safe while others update.
    template<typename F, typename Result>
        requires std::invocable<F&, const mapped_type&>
    [[nodiscard]] Result visit(const map_key& key, F f, Result missing) const
        requires(has<R, urd::dense> || has<R, urd::concurrent>)
    { return representation().visit(key, f, missing); }

    /// Inserts `value` where `key` has none, else replaces the value by combine(value held, value): a hull of
    /// intervals, the lower of two costs. Whether the Store changed, as fixpoints ask. Next to insert_or_assign.
    template<typename Combine>
        requires std::invocable<Combine&, const mapped_type&, const mapped_type&>
    bool insert_or_combine(const map_key& key, const mapped_type& value, Combine combine)
        requires grows<S> && std::copy_constructible<map_key> && std::copy_constructible<mapped_type>
    {
        if (representation().try_emplace(key, value).second)
            return true;
        auto& held = representation().at(key);
        auto combined = mapped_type(combine(std::as_const(held), value));
        if (EqualTo<mapped_type> {}(combined, held))
            return false;
        held = std::move(combined);
        return true;
    }

    template<typename Combine,
             urd::fixed_string Reason = "insert_or_combine(key, value, combine): the key or the value is move-only: both are copied where the key is new">
        requires std::invocable<Combine&, const mapped_type&, const mapped_type&>
    bool insert_or_combine(const map_key& key, const mapped_type& value, Combine combine)
        requires grows<S> && (denied<Reason, map_key> || denied<Reason, mapped_type>)
    URD_DENY("insert_or_combine(key, value, combine): the key or the value is move-only: both are copied where the key is new");

private:
    [[nodiscard]] const R& representation() const { return store_access::of<Derived>(*this); }

    [[nodiscard]] R& representation() { return store_access::of<Derived>(*this); }
};

}  // namespace urd::detail::facet

namespace urd::detail
{

/// When a Store has this facet: from its spec S.
template<>
struct facet_condition<facet::values_by_key> : facet_defaults
{
    template<typename R, typename S>
    static constexpr bool on()
    { return has<S, unique>; }
};

template<>
struct facet_operations<facet::values_by_key>
{
    using offered = operation_list<operation::lookup>;
};

}  // namespace urd::detail
