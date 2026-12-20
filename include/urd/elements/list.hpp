// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// A list as a record of its own: a sorted set of elements of kind K, interned, so that a record holds it by its key
// (urd::index<List<K>>, its builder a urd::child), equal lists (the empty one among them) are stored once, and a list's
// key identifies it.

#pragma once

#include "urd/elements/child.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/data.hpp"
#include "urd/elements/index.hpp"
#include "urd/elements/view_decl.hpp"
#include "urd/repr/sequences/flat_sequence.hpp"
#include "urd/repr/sequences/sequence.hpp"
#include "urd/store.hpp"
#include "urd/tags.hpp"

#include <boost/mp11/utility.hpp>
#include <string_view>
#include <utility>

namespace urd
{
/// A list of records of kind K (sorted, each once), interned.
template<typename K>
struct List
{
    static constexpr std::string_view name = urd::joined_name<"List", K::name>;
    using storage = interned;
};

namespace detail
{
/// What a list's record holds of an element: the key of an interned K, a K's value otherwise.
template<typename K>
using list_record_element_t = boost::mp11::mp_eval_if_c<!InternedKind<K>, data<K>, key, K>;

/// What a list's builder holds of an element: a child of an interned K, a K's value otherwise (as its record holds it).
template<typename K, typename C>
using list_builder_element_t = boost::mp11::mp_eval_if_c<!InternedKind<K>, data<K>, child, K, C>;
}  // namespace detail

template<typename K>
using list_record_element_t = detail::list_record_element_t<K>;

template<typename K, typename C>
using list_builder_element_t = detail::list_builder_element_t<K, C>;

template<typename K>
struct data<List<K>>
{
    key<List<K>> index;
    Store<sequence<list_record_element_t<K>>, flat> elements;

    data() = default;

    explicit data(Store<sequence<list_record_element_t<K>>, flat> elements_) : index(), elements(std::move(elements_)) {}

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    using fields = Fields<field<"elements", &data::elements, sorted, unique>>;

    [[nodiscard]] key<List<K>> key() const noexcept { return urd::key<List<K>>(index); }
};

/// The builder of a list: its elements, a sequence.
template<typename K, typename C>
struct builder<List<K>, C>
{
    key<List<K>> index;
    Store<sequence<list_builder_element_t<K, C>>> elements;

    using fields = Fields<field<"elements", &builder::elements>>;
};

/// A list's view: its elements' views.
template<typename K, typename V>
struct view_mixin<List<K>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] auto elements() const { return self().template member<&record_of<V>::elements>(); }
};
}  // namespace urd
