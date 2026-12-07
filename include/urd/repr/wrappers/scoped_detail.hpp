// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/concepts.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/core/gtl_memory.hpp"
#include "urd/repr/core/std_memory.hpp"
#include "urd/repr/wrappers/scoped_fwd.hpp"
#include "urd/traits.hpp"

#include <algorithm>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

namespace urd::detail
{

template<typename S>
struct representation_of<scoped_map_decl, S>
{
    using type = repr::ScopedMap<typename S::key_type, typename S::mapped_type>;
};

template<typename S>
struct representation_of<scoped_tree_map_decl, S>
{
    using type = repr::ScopedTreeMap<typename S::key_type, typename S::mapped_type>;
};

template<typename S>
struct representation_of<scoped_dense_map_decl, S>
{
    using type = repr::ScopedDenseMap<typename S::key_type, typename S::mapped_type>;
};

}  // namespace urd::detail
