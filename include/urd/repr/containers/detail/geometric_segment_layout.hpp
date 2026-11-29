// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef URD_REPR_CONTAINERS_DETAIL_GEOMETRIC_SEGMENT_LAYOUT_HPP_
#define URD_REPR_CONTAINERS_DETAIL_GEOMETRIC_SEGMENT_LAYOUT_HPP_

#include <bit>
#include <concepts>
#include <cstddef>
#include <limits>

namespace urd::repr::detail
{

template<size_t FirstSegmentSize, std::unsigned_integral Index = size_t>
struct GeometricSegmentLayout
{
    static_assert(std::has_single_bit(FirstSegmentSize));

    static constexpr size_t shift = std::countr_zero(FirstSegmentSize);
    static constexpr size_t max_segments = std::numeric_limits<Index>::digits - shift;

    static constexpr size_t segment_index(Index index) noexcept
    {
        const auto quotient = index >> shift;
        if constexpr (shift == 0)
            return quotient == std::numeric_limits<Index>::max() ? max_segments :
                                                                   static_cast<size_t>(std::bit_width(static_cast<Index>(quotient + Index { 1 })) - 1);
        else
            return static_cast<size_t>(std::bit_width(static_cast<Index>(quotient + Index { 1 })) - 1);
    }

    static constexpr size_t segment_offset(Index index, size_t segment) noexcept
    {
        const auto quotient = index >> shift;
        const auto remainder = index & static_cast<Index>(FirstSegmentSize - 1);
        return (static_cast<size_t>(quotient - ((Index { 1 } << segment) - 1)) << shift) + static_cast<size_t>(remainder);
    }

    static constexpr size_t segment_capacity(size_t segment) noexcept { return FirstSegmentSize << segment; }
};

}  // namespace urd::repr::detail

#endif
