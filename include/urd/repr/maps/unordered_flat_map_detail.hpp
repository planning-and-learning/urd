// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/repr/maps/unordered_flat_map_fwd.hpp"
#include "urd/elements/prehashed.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/core/gtl_memory.hpp"
#include "urd/traits.hpp"

namespace urd::detail
{

template<typename S>
struct representation_of<unordered_flat_map_decl, S>
{
    using type = gtl::flat_hash_map<typename S::key_type, typename S::mapped_type, prehash_hash<typename S::key_type>, prehash_equal<typename S::key_type>>;
};

}  // namespace urd::detail
