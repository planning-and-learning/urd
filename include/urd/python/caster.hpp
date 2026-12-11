// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/kinds.hpp"
#include "urd/repr/core/numbered.hpp"
#include "urd/store.hpp"
#include "urd/traits.hpp"

#include <concepts>
#include <nanobind/nanobind.h>
#include <nanobind/stl/detail/nb_dict.h>
#include <nanobind/stl/detail/nb_list.h>
#include <nanobind/stl/detail/nb_set.h>
#include <utility>

// nanobind type casters for urd Stores: a sequence Store converts as std::vector does (a list), a set Store as
// std::set (a set), a map Store with one value per key as std::map (a dict), with nanobind's own casters. Which Stores
// convert is decided by their representation: the header in urd/python/ named as the representation's in urd/repr/
// (urd/python/values/unordered_flat_set.hpp for urd/repr/values/unordered_flat_set.hpp) switches it on, so a binding
// includes the caster of each representation its Stores resolve to, as it includes the representation itself. A
// multimap has no caster: a dict holds one value per key.

namespace urd::python
{

/// Whether a Store whose representation is R converts to and from Python: specialized by R's header in urd/python/.
template<typename R>
inline constexpr bool casts = false;

/// A numbered container (urd/repr/core/numbered.hpp: the representation of a Store that hands out indices, a
/// positional set or an interner) converts as its container does. Only to Python: built from Python, it would have no
/// number (urd::layer) to be built with.
template<typename R>
inline constexpr bool casts<repr::Numbered<R>> = casts<R>;

/// A Store whose representation converts.
template<typename S>
concept castable = casts<typename S::representation>;

}  // namespace urd::python

NAMESPACE_BEGIN(NB_NAMESPACE)
NAMESPACE_BEGIN(detail)

/// A sequence Store: a list.
template<typename Kind, typename... Tags>
    requires urd::python::castable<urd::Store<Kind, Tags...>> && std::same_as<typename urd::traits_t<urd::Store<Kind, Tags...>>::kind, urd::sequence_kind>
struct type_caster<urd::Store<Kind, Tags...>> : list_caster<urd::Store<Kind, Tags...>, typename urd::Store<Kind, Tags...>::value_type>
{
};

/// A set Store: a set. Its keys are taken as it yields them, by reference or by value (a dense set's).
template<typename Kind, typename... Tags>
    requires urd::python::castable<urd::Store<Kind, Tags...>> && std::same_as<typename urd::traits_t<urd::Store<Kind, Tags...>>::kind, urd::set_kind>
struct type_caster<urd::Store<Kind, Tags...>> : set_caster<urd::Store<Kind, Tags...>, typename urd::Store<Kind, Tags...>::key_type>
{
    /// A pointer: None where it is null (the overload NB_TYPE_CASTER gives, hidden by the one below).
    template<typename T>
    static handle from_cpp(T* src, rv_policy policy, cleanup_list* cleanup) noexcept
    {
        if (src == nullptr)
            return none().release();
        return from_cpp(*src, policy, cleanup);
    }

    template<typename T>
    static handle from_cpp(T&& src, rv_policy policy, cleanup_list* cleanup) noexcept
    {
        using KeyCaster = make_caster<typename urd::Store<Kind, Tags...>::key_type>;
        object result = steal(PySet_New(nullptr));
        if (!result.is_valid())
            return {};
        for (auto&& key : std::forward<T>(src))
        {
            const object item = steal(KeyCaster::from_cpp(key, policy, cleanup));
            if (!item.is_valid() || PySet_Add(result.ptr(), item.ptr()) != 0)
                return {};
        }
        return result.release();
    }
};

/// A map Store with one value per key: a dict.
template<typename Kind, typename... Tags>
    requires urd::python::castable<urd::Store<Kind, Tags...>> && std::same_as<typename urd::traits_t<urd::Store<Kind, Tags...>>::kind, urd::map_kind>
             && urd::has<urd::traits_t<urd::Store<Kind, Tags...>>, urd::unique>
struct type_caster<urd::Store<Kind, Tags...>> :
    dict_caster<urd::Store<Kind, Tags...>, typename urd::Store<Kind, Tags...>::key_type, typename urd::Store<Kind, Tags...>::mapped_type>
{
    /// Its entries, each a key and its value as the Store hands them out (a pair made per entry, not one it holds: so
    /// taken by auto&&, which nanobind's dict_caster does not, for a Store given as an rvalue).
    /// A pointer: None where it is null (the overload NB_TYPE_CASTER gives, hidden by the one below).
    template<typename T>
    static handle from_cpp(T* src, rv_policy policy, cleanup_list* cleanup) noexcept
    {
        if (src == nullptr)
            return none().release();
        return from_cpp(*src, policy, cleanup);
    }

    template<typename T>
    static handle from_cpp(T&& src, rv_policy policy, cleanup_list* cleanup) noexcept
    {
        using KeyCaster = make_caster<typename urd::Store<Kind, Tags...>::key_type>;
        using ValueCaster = make_caster<typename urd::Store<Kind, Tags...>::mapped_type>;
        object result = steal(PyDict_New());
        if (!result.is_valid())
            return {};
        for (auto&& entry : std::forward<T>(src))
        {
            const object key = steal(KeyCaster::from_cpp(entry.first, policy, cleanup));
            const object value = steal(ValueCaster::from_cpp(entry.second, policy, cleanup));
            if (!key.is_valid() || !value.is_valid() || PyDict_SetItem(result.ptr(), key.ptr(), value.ptr()) != 0)
                return {};
        }
        return result.release();
    }
};

NAMESPACE_END(detail)
NAMESPACE_END(NB_NAMESPACE)
