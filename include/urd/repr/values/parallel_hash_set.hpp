// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// gtl's sharded hash sets (flat, or a node per element), defined. Include it where a Store resolves to one.

#include "urd/repr/values/parallel_hash_set_detail.hpp"
#include "urd/repr/values/parallel_hash_set_fwd.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/core/gtl_memory.hpp"
#include "urd/traits.hpp"

#include <cstddef>
#include <gtl/phmap.hpp>

template<>
struct urd::include<"urd/repr/values/parallel_hash_set.hpp">
{
};

