// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/cost.hpp"
#include "urd/store/types.hpp"

#include <cstddef>
#include <initializer_list>
#include <utility>
#include <vector>

namespace urd::detail::facet
{

/// A fixed shape: its rows' contents go back to their defaults, the shape stays.
template<typename Derived, typename R, typename S>
class shape
{
public:
    /// Every element back to its default, every bit unset; with proportional_clear, in the rows handed out to change
    /// since the last reset only.
    void reset() { store_access::of<Derived>(*this).reset(); }
};

}  // namespace urd::detail::facet

namespace urd::detail
{

/// When a Store has this facet: from its spec S.
template<>
struct facet_condition<facet::shape> : facet_defaults
{
    template<typename R, typename S>
    static constexpr bool on()
    { return has<S, fixed_shape>; }
};

template<>
struct facet_operations<facet::shape>
{
    using offered = operation_list<operation::access>;
};

}  // namespace urd::detail
