// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/store/shape_detail.hpp"
#include "urd/cost.hpp"
#include "urd/store/types.hpp"

#include <cstddef>
#include <concepts>
#include <initializer_list>
#include <ranges>
#include <utility>
#include <vector>

namespace urd
{

/// How long each row of a fixed_shape Store is, in order: what such a Store is built from (its kind says so,
/// urd/kinds.hpp: builds_from). A row container takes the lengths as they are.
struct row_lengths
{
    std::vector<std::size_t> lengths;

    row_lengths(std::initializer_list<std::size_t> each) : lengths(each) {}

    explicit row_lengths(std::vector<std::size_t> each) : lengths(std::move(each)) {}

    /// `count` rows, each `length` long.
    row_lengths(std::size_t count, std::size_t length) : lengths(count, length) {}

    /// The lengths a range gives, in order (a sequence Store of them, say).
    template<std::ranges::input_range Lengths>
        requires std::convertible_to<std::ranges::range_reference_t<const Lengths&>, std::size_t>
    explicit row_lengths(const Lengths& each) : lengths(std::ranges::begin(each), std::ranges::end(each))
    {
    }

    operator const std::vector<std::size_t>&() const { return lengths; }  // NOLINT(google-explicit-constructor,hicpp-explicit-conversions)
};

}  // namespace urd

