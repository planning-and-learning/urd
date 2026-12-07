// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// What urd's traits say about a registered container, derived from its declaration (urd/registry/declaration.hpp)
// and written nowhere else: container_traits (what it provides, where its template arguments give elements it takes),
// container_costs and container_synopsis (the declaration's), and defined_in (its own header, the last of its headers).

#include "urd/cost.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/registry/derived_detail.hpp"
#include "urd/traits.hpp"

#include <type_traits>

namespace urd
{

/// What representation R is: `id`, a short stable name (`unordered_flat_set`); `description`, what it is
/// (`gtl::flat_hash_set (open-addressing hash table)`); and `holds`, what it keeps besides its elements, where
/// its memory goes. Declared for every registered representation; none here.
template<typename R>
struct container_synopsis
{
};

template<detail::declared_container R>
struct container_traits<R>
{
    static constexpr detail::property_set urd_properties = detail::takes_v<R> ? detail::declaration_t<R>::provides : detail::property_set::roots();
};

template<detail::declared_container R>
struct container_costs<R> : detail::declaration_t<R>::operation_costs
{
};

template<detail::declared_container R>
struct container_synopsis<R>
{
    static constexpr std::string_view id = detail::declaration_t<R>::id;
    static constexpr std::string_view description = detail::declaration_t<R>::description;
    static constexpr std::string_view holds = detail::declaration_t<R>::holds;
};

template<detail::declared_container R>
inline constexpr auto defined_in<R> = detail::fixed_string<detail::declaration_t<R>::headers.back().size() + 1>(detail::declaration_t<R>::headers.back());

}  // namespace urd
