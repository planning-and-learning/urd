// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <algorithm>
#include <bit>
#include <cstddef>

namespace urd::repr
{

/// Elements in the first segment of a segmented container; later segments grow geometrically.
inline constexpr std::size_t default_first_segment_size = 32;

/// The same for a sequence of T: fewer (one at least) where T is large, so that the first segment takes about a page.
template<typename T>
inline constexpr std::size_t first_segment_size_of = std::bit_floor(std::clamp<std::size_t>(4096 / sizeof(T), 1, default_first_segment_size));

/// Arrays in the first segment of the bit-packed and block array pools.
inline constexpr std::size_t default_first_array_segment_size = 16;

/// Bytes in the first segment of byte storage (raw array and vector pools, segmented buffers).
inline constexpr std::size_t default_first_segment_bytes = 1024;

}  // namespace urd::repr
