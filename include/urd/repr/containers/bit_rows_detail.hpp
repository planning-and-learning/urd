// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/config.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/repr/containers/bit.hpp"
#include "urd/repr/containers/uniform_rows.hpp"
#include "urd/tags.hpp"
#include <cassert>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <ranges>
#include <span>
#include <stdexcept>
#include <type_traits>

namespace urd::repr
{
namespace detail
{

/// The packed values of rows (urd/repr/containers/bit.hpp): read and written at an absolute bit, through relaxed atomics
/// where threads read rows while one appends (a new row's first bits may share a block with a row being read).
template<bool ThreadSafe>
struct packed_words
{
    using word = urd::word_t;

    /// The `width` bits at bit `at` (width 1 to word_bits), which may span two words.
    [[nodiscard]] static word get(const word* words, std::size_t at, std::uint8_t width) noexcept
    {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic): the word of bit `at`; the words end with a word of room (bit::packed_blocks)
        const auto from = std::span<const word>(words + (at / word_bits), 2);
        const auto offset = static_cast<std::uint8_t>(at % word_bits);
        if constexpr (ThreadSafe)
            return bit::atomic_read_int<word>(from, offset, width);
        else
            return bit::read_int<word>(from, offset, width);
    }

    /// Writes `value` into the `width` bits at bit `at`, keeping the bits around them.
    static void set(word* words, std::size_t at, std::uint8_t width, word value) noexcept
    {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic): the word of bit `at`; the words end with a word of room (bit::packed_blocks)
        const auto into = std::span<word>(words + (at / word_bits), 2);
        const auto offset = static_cast<std::uint8_t>(at % word_bits);
        if constexpr (ThreadSafe)
            bit::atomic_write_int<word>(into, value, offset, width);
        else
            bit::write_int<word>(into, value, offset, width);
    }
};

}  // namespace detail
}  // namespace urd::repr
