// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/concepts.hpp"
#include "urd/memory.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/core/position_iterator.hpp"
#include "urd/repr/maps/dense_map_fwd.hpp"
#include "urd/repr/maps/ordered_map_fwd.hpp"
#include "urd/repr/values/dense_set_fwd.hpp"
#include "urd/repr/values/indexed_fwd.hpp"
#include "urd/traits.hpp"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace urd::detail
{

template<typename S>
struct representation_of<ordered_map_decl, S>
{
    using type = repr::OrderedMap<repr::IndexedSet<typename S::key_type>, typename S::mapped_type>;
};

template<typename S>
struct representation_of<dense_ordered_map_decl, S>
{
    using type = repr::OrderedMap<repr::SparseSet<typename S::key_type, true>, typename S::mapped_type>;
};

}  // namespace urd::detail
