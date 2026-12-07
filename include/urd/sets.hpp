// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// Operations on any set, written once from its primitives, which a set that does better overrides (the brokkr coding
// rule "Derived operations"): the default, and an overload constrained by what promises better. A dense set (a bitset)
// combines a word at a time inside urd, so that no public interface hands out bits.

#include "urd/repr/values/dense_set.hpp"
#include "urd/sets_concepts.hpp"
#include "urd/sets_detail.hpp"
#include "urd/store.hpp"
#include "urd/tags.hpp"

#include <concepts>
#include <ranges>
#include <utility>

namespace urd
{

/// Sets `into` to the elements `lhs` and `rhs` share, its storage reused: the intersection without a copy first.
/// `into` may be `lhs` or `rhs`.
template<combinable_set Set>
void set_intersection(const Set& lhs, const Set& rhs, Set& into)
{ detail::set_intersection_by_iteration(lhs, rhs, into); }

template<combinable_set Set>
    requires detail::set_by_words<Set>
void set_intersection(const Set& lhs, const Set& rhs, Set& into)
{
    detail::dense_words::assign_intersection(detail::store_access::representation(into),
                                             detail::store_access::representation(lhs),
                                             detail::store_access::representation(rhs));
}

}  // namespace urd
