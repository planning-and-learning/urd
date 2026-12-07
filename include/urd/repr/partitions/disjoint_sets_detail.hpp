// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/requirements.hpp"
#include "urd/memory.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/partitions/disjoint_sets_fwd.hpp"
#include "urd/traits.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <numeric>
#include <utility>
#include <vector>

namespace urd::detail
{

template<typename S>
struct representation_of<disjoint_sets_decl, S>
{
    using type = repr::DisjointSets<typename S::element_type>;
};

}  // namespace urd::detail
