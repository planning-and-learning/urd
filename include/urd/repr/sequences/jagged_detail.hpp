// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/config.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/memory.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/containers/bitset_span.hpp"
#include "urd/repr/core/position_iterator.hpp"
#include "urd/repr/sequences/rows_fwd.hpp"
#include "urd/repr/values/dense_set_detail.hpp"
#include "urd/repr/values/sparse_set.hpp"
#include "urd/traits.hpp"

#include <algorithm>
#include <cassert>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

namespace urd::detail
{

template<typename S>
struct representation_of<jagged_decl, S>
{
    using type = repr::Jagged<typename S::element_type>;
};

template<typename S>
struct representation_of<fixed_jagged_decl, S>
{
    using type = repr::Jagged<typename S::element_type>;
};

template<typename S>
struct representation_of<tracked_jagged_decl, S>
{
    using type = repr::Jagged<typename S::element_type, true>;
};

}  // namespace urd::detail
