// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// A multimap by key index in compressed sparse rows, defined. Include it where a Store resolves to one.

#include "urd/registry/declaration.hpp"
#include "urd/repr/maps/grouped_multimap.hpp"
#include "urd/repr/maps/index_groups.hpp"
#include "urd/traits.hpp"

template<>
struct urd::include<"urd/repr/maps/csr_multimap.hpp">
{
};

namespace urd::detail
{

template<typename S>
struct representation_of<csr_multimap_decl, S>
{
    using type = repr::CsrMultiMap<typename S::key_type, typename S::mapped_type>;
};

}  // namespace urd::detail
