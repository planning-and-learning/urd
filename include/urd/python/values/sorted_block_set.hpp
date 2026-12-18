// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// Stores represented by urd/repr/values/sorted_block_set.hpp convert to and from Python (urd/python/caster.hpp).

#include "urd/python/caster.hpp"
#include "urd/repr/values/sorted_block_set.hpp"

#include <cstddef>

namespace urd::python
{

template<typename T, typename Compare, std::size_t Block>
inline constexpr bool casts<repr::SortedBlockSet<T, Compare, Block>> = true;

}  // namespace urd::python
