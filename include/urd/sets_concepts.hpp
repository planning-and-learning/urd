// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/repr/values/dense_set.hpp"
#include "urd/store.hpp"
#include "urd/tags.hpp"

#include <concepts>
#include <ranges>
#include <utility>

namespace urd
{
/// A set to combine: membership, insertion, clearing, and its elements in a range.
template<typename Set>
concept combinable_set = requires(Set& set, const Set& read, std::ranges::range_value_t<Set> key) {
    set.insert(key);
    set.clear();
    { read.contains(key) } -> std::convertible_to<bool>;
};
}  // namespace urd
