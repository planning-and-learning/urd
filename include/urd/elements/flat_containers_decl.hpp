// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef URD_ELEMENTS_FLAT_CONTAINERS_DECL_HPP_
#define URD_ELEMENTS_FLAT_CONTAINERS_DECL_HPP_

// The flat variant a record holds alternatives in (cista's), declared: what a declarations header names in an alias
// without cista's containers (urd/elements/flat_containers.hpp defines them, and their traits).

#include "urd/elements/index.hpp"

#include <boost/mp11/algorithm.hpp>

namespace cista
{
template<typename... T>
struct variant;
}  // namespace cista

namespace urd
{

/// cista's variant (cista::offset::variant names the same template).
template<typename... Ts>
using flat_variant = ::cista::variant<Ts...>;

/// The flat_variant of the indices of a type list's tags.
template<typename L>
using index_variant = boost::mp11::mp_apply<flat_variant, boost::mp11::mp_transform<index, L>>;

}  // namespace urd

#endif
