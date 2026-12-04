// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// Boost's flat map and multimap (a sorted vector of entries), defined. Include it where a Store resolves to one.

#include "urd/repr/maps/flat_map_detail.hpp"
#include "urd/repr/maps/flat_map_fwd.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/core/boost_memory.hpp"
#include "urd/traits.hpp"

#include <boost/container/flat_map.hpp>

template<>
struct urd::include<"urd/repr/maps/flat_map.hpp">
{
};

