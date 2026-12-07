// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/concepts.hpp"
#include "urd/elements/equal_to.hpp"
#include "urd/elements/hash.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/core/gtl_memory.hpp"
#include "urd/repr/maps/grouped_fwd.hpp"
#include "urd/repr/maps/grouped_multimap.hpp"
#include "urd/traits.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

namespace urd::detail
{

template<typename S>
struct representation_of<posting_map_decl, S>
{
    using type = repr::PostingMap<typename S::key_type, typename S::mapped_type>;
};

template<typename S>
struct representation_of<chained_posting_map_decl, S>
{
    using type = repr::ChainedPostingMap<typename S::key_type, typename S::mapped_type>;
};

}  // namespace urd::detail
