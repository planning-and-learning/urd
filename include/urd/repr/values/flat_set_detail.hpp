// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/hash.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/core/boost_memory.hpp"
#include "urd/repr/values/flat_set_fwd.hpp"
#include "urd/traits.hpp"

#include <boost/container/flat_set.hpp>

namespace urd::detail
{

template<typename S>
struct representation_of<flat_set_decl, S>
{
    using type = boost::container::flat_set<typename S::element_type, typename S::order_type>;
};

template<typename S>
struct representation_of<flat_multiset_decl, S>
{
    using type = boost::container::flat_multiset<typename S::element_type, typename S::order_type>;
};

}  // namespace urd::detail
