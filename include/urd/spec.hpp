// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/requirements.hpp"
#include "urd/kinds.hpp"
#include "urd/property_set.hpp"
#include "urd/spec_detail.hpp"
#include "urd/traits.hpp"

#include <algorithm>
#include <array>
#include <boost/mp11.hpp>
#include <concepts>
#include <cstddef>
#include <initializer_list>
#include <ranges>
#include <type_traits>
#include <utility>
#include <vector>

namespace urd
{

// What a Store is asked for: its kind with its element types (set<K>, map<K, V>, …; urd/kinds.hpp), then tags
// (urd/tags.hpp), workloads such as small and order_by<C> among them, in any order.

/// A Store's request in canonical form: its kind with its element types (set<K>, map<K, V>, …), the comparator that
/// orders it (its order_by<C>'s, else urd::Less), the key its slots are kept by (its keyed<K>'s, else void), and its
/// answers, one per category that says more than none, each in its category's enum, in the order of its kind's request format. Whatever order the tags were
/// listed in, equal requests give equal specs, and so equal Store types; compilers print the kind and the answers by name (urd::order::sorted). Its types are
/// its kind's: a set has keys, a map keys and mapped values, a sequence values; nothing it lacks.
template<typename Kind, typename Compare, typename Key, auto... Answers>
struct spec : Kind
{
    /// What the Store is (urd/kinds.hpp).
    using kind = typename Kind::kind;
    /// What orders it.
    using order_type = Compare;
    /// What its slots are acquired and kept by (keyed<K>), else void.
    using slot_key_type = Key;
    /// What the Store promises: the request's tags, with what they mean (its kind's meaning, urd/kinds.hpp).
    static constexpr detail::property_set urd_properties = detail::property_set::of({ tag(Answers)... });

    /// What its container must guarantee: the promise, but for what the Store keeps itself (its kind's asks).
    static constexpr detail::property_set required = kind::asks(urd_properties);
    /// What it promises its container (its kind's promises): what a container may rely on.
    static constexpr detail::property_set promised = kind::promises(urd_properties);
    /// Whether its elements form a range urd reads: its kind lists the iteration facet (a queue only visits them).
    static constexpr bool iterable = detail::listed_facet<detail::facet::iteration, detail::facets_of<kind>>;
};

/// Whether X is a Store of Kind (its kind and element types: set<int>, map<K, V>, …) whose request holds at least Tags
/// (a stronger answer holds a weaker one: frozen holds monotone). A function that takes `const store_of<set<int>,
/// sorted> auto&` accepts every such Store, whatever else its request states and in whatever order; only definitions
/// spell a Store's whole request.
template<typename X, typename Kind, typename... Tags>
concept store_of = is_store<std::remove_cvref_t<X>> && std::derived_from<traits_t<std::remove_cvref_t<X>>, Kind> && has<std::remove_cvref_t<X>, Tags...>;

}  // namespace urd
