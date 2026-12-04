// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/sets_concepts.hpp"
#include "urd/repr/values/dense_set.hpp"
#include "urd/store.hpp"
#include "urd/tags.hpp"
#include <concepts>
#include <ranges>
#include <utility>

namespace urd
{
namespace detail
{

/// The default: the elements of `lhs` that `rhs` holds, one at a time.
template<combinable_set Set>
void set_intersection_by_iteration(const Set& lhs, const Set& rhs, Set& into)
{
    if (&into == &lhs || &into == &rhs)
    {
        auto result = Set(lhs);
        set_intersection_by_iteration(lhs, rhs, result);
        into = std::move(result);
        return;
    }
    into.clear();
    for (const auto& key : lhs)
        if (rhs.contains(key))
            into.insert(key);
}

/// Whether Set keeps the words of a bitset: then sets combine a word at a time.
template<typename Set>
concept set_by_words = is_store<Set> && has<typename Set::representation, dense, canonical>;

}  // namespace detail
}  // namespace urd
