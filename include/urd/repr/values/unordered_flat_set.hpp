// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// gtl's open-addressing hash set, defined. Include it where a Store resolves to one.

#include "urd/elements/prehashed.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/core/gtl_memory.hpp"
#include "urd/repr/values/unordered_flat_set_fwd.hpp"
#include "urd/traits.hpp"

template<>
struct urd::include<"urd/repr/values/unordered_flat_set.hpp">
{
};

namespace urd::detail
{

template<typename S>
struct representation_of<unordered_flat_set_decl, S>
{
    using type = gtl::flat_hash_set<typename S::element_type, prehash_hash<typename S::element_type>, prehash_equal<typename S::element_type>>;
};

}  // namespace urd::detail
