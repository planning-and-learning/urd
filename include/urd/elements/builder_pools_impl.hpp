// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// The definitions of BuilderPools (builder_pools.hpp): its pools (Impl, a tuple of slot stores, one per kind) and its
// members. Included by the source that instantiates a library's pools (builder_pools_instantiations.hpp), and by code
// whose pools are not a library's (tests).

#include "urd/elements/builder_pools.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/handle.hpp"
#include "urd/repr/slots/slots.hpp"
#include "urd/store.hpp"

#include <boost/mp11.hpp>
#include <memory>
#include <optional>
#include <tuple>

namespace urd
{

template<typename C, typename... Ts>
struct BuilderPools<C, boost::mp11::mp_list<Ts...>>::Impl
{
    std::tuple<std::optional<Store<slots<pooled_builder<Ts, C>>>>...> pools;

    Impl()
    {
        std::apply([](auto&... pool) { (pool.emplace(), ...); }, pools);
    }

    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;
    Impl(Impl&&) = delete;
    Impl& operator=(Impl&&) = delete;

    /// Its pools destroyed in list order (std::tuple promises none): a builder that went back to its pool holds its parts
    /// until it is checked out again, so a list names each kind before the kinds of its parts, whose pools then outlive it.
    ~Impl()
    {
        std::apply([](auto&... pool) { (pool.reset(), ...); }, pools);
    }
};

template<typename C, typename... Ts>
BuilderPools<C, boost::mp11::mp_list<Ts...>>::BuilderPools() : m_impl(std::make_unique<Impl>())
{
}

template<typename C, typename... Ts>
BuilderPools<C, boost::mp11::mp_list<Ts...>>::~BuilderPools()  // NOLINT(modernize-use-equals-default): GCC rejects an explicit instantiation
                                                               // of an out-of-line = default
{
}

template<typename C, typename... Ts>
template<typename T>
handle<pooled_builder<T, C>> BuilderPools<C, boost::mp11::mp_list<Ts...>>::do_checkout()
{
    constexpr auto at = boost::mp11::mp_find<boost::mp11::mp_list<Ts...>, T>::value;
    auto built = std::get<at>(m_impl->pools)->make_handle();
    clear_fields(*built);
    if constexpr (HoldsIndex<pooled_builder<T, C>>)
        built->index = {};
    return built;
}

}  // namespace urd
