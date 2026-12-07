// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// The definitions of BuilderPools (builder_pools.hpp): its pools (detail::builder_pool, a slot store of one kind's builders) and its
// members. Included by the source that instantiates a library's pools (builder_pools_instantiations.hpp), and by code
// whose pools are not a library's (tests).

#include "urd/elements/builder_pools.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/handle.hpp"
#include "urd/repr/slots/slots.hpp"
#include "urd/store.hpp"

#include <boost/mp11.hpp>

namespace urd
{

template<typename T, typename C>
struct detail::builder_pool
{
    Store<slots<pooled_builder<T, C>>> builders;
};

template<typename C, typename... Ts>
BuilderPools<C, boost::mp11::mp_list<Ts...>>::BuilderPools()
{
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory): each base owns its pool; the destructor deletes them in list order
    ((static_cast<detail::builder_pool_at<Ts, C>&>(*this).pool = new detail::builder_pool<Ts, C>()), ...);
}

/// Its pools destroyed in list order (the fold runs left to right): a builder that went back to its pool holds its parts
/// until it is checked out again, so a list names each kind before the kinds of its parts, whose pools then outlive it.
template<typename C, typename... Ts>
BuilderPools<C, boost::mp11::mp_list<Ts...>>::~BuilderPools()
{ (delete static_cast<detail::builder_pool_at<Ts, C>&>(*this).pool, ...); }

template<typename C, typename... Ts>
template<typename T>
handle<pooled_builder<T, C>> BuilderPools<C, boost::mp11::mp_list<Ts...>>::do_checkout()
{
    auto built = static_cast<detail::builder_pool_at<T, C>&>(*this).pool->builders.make_handle();
    clear_fields(*built);
    if constexpr (HoldsIndex<pooled_builder<T, C>>)
        built->index = {};
    return built;
}

}  // namespace urd
