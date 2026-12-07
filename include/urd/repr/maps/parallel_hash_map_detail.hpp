// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/prehashed.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/core/gtl_memory.hpp"
#include "urd/repr/maps/parallel_hash_map_fwd.hpp"
#include "urd/traits.hpp"

#include <concepts>
#include <cstddef>
#include <gtl/phmap.hpp>
#include <memory>
#include <mutex>
#include <optional>
#include <type_traits>
#include <utility>

namespace urd::detail
{

template<typename S>
struct representation_of<parallel_hash_map_decl, S>
{
    using type = repr::ParallelHashMap<typename S::key_type, typename S::mapped_type>;
};

template<typename S>
struct representation_of<parallel_node_hash_map_decl, S>
{
    using type = repr::ParallelNodeHashMap<typename S::key_type, typename S::mapped_type>;
};

}  // namespace urd::detail
