// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/concepts.hpp"
#include "urd/elements/handle.hpp"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace urd
{
/// The heap bytes `held` owns beyond sizeof(held) (urd/memory.hpp).
template<typename T>
[[nodiscard]] std::size_t memory_usage(const T& held);

namespace detail
{

/// The heap bytes the elements of `range` own, each its memory_usage.
template<std::ranges::range R>
std::size_t held_bytes(const R& range)
{
    std::size_t result = 0;
    for (const auto& each : range)
        result += memory_usage(each);
    return result;
}

}  // namespace detail
}  // namespace urd
