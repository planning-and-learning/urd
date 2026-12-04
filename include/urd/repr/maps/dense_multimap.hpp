// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// A multimap by key index with a growing row per key, defined. Include it where a Store resolves to one.

#include "urd/repr/maps/dense_multimap_detail.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/maps/dense_groups.hpp"
#include "urd/repr/maps/grouped_multimap.hpp"
#include "urd/traits.hpp"

template<>
struct urd::include<"urd/repr/maps/dense_multimap.hpp">
{
};

