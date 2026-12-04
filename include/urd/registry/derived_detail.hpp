// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/cost.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/traits.hpp"
#include <type_traits>

namespace urd
{
namespace detail
{

/// Whether R is a registered container: one with a declaration.
template<typename R>
concept declared_container = requires {
    typename declaration_of<R>::declaration;
    declaration_of<R>::roles;
};
template<typename R>
using declaration_t = typename declaration_of<R>::declaration;

/// Whether R takes the elements its template arguments give: what they are meets what its declaration relies on about
/// its roles (its elements', values' and rows' tags; what a Store must state is a request's to promise).
template<declared_container R>
inline constexpr bool takes_v = promises(declaration_of<R>::roles, facts_where(declaration_t<R>::relies_on, true));

}  // namespace detail
}  // namespace urd
