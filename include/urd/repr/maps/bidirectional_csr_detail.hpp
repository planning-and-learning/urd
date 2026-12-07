// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/requirements.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/maps/grouped_fwd.hpp"
#include "urd/repr/maps/grouped_multimap.hpp"
#include "urd/repr/maps/index_groups.hpp"
#include "urd/traits.hpp"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <numeric>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

namespace urd::detail
{

template<typename S>
struct representation_of<bidirectional_csr_decl, S>
{
    using type = repr::BidirectionalCsr<typename S::key_type, typename S::mapped_type>;
};

}  // namespace urd::detail
