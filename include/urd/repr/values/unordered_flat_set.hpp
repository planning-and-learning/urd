// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// gtl's open-addressing hash set, defined. Include it where a Store resolves to one.

#include "urd/repr/values/unordered_flat_set_detail.hpp"
#include "urd/repr/values/unordered_flat_set_fwd.hpp"
#include "urd/elements/prehashed.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/core/gtl_memory.hpp"
#include "urd/traits.hpp"

template<>
struct urd::include<"urd/repr/values/unordered_flat_set.hpp">
{
};

