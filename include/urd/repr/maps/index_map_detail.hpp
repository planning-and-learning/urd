// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/config.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/hash.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/memory.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/containers/segmented_vector.hpp"
#include "urd/repr/containers/spin_mutex.hpp"
#include "urd/repr/maps/dense_map_fwd.hpp"
#include "urd/traits.hpp"

#include <algorithm>
#include <atomic>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <mutex>
#include <optional>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace urd::detail
{

template<typename S>
struct representation_of<dense_map_decl, S>
{
    using type = repr::IndexMap<typename S::key_type, typename S::mapped_type, false>;
};

template<typename S>
struct representation_of<stable_dense_map_decl, S>
{
    using type = repr::IndexMap<typename S::key_type, typename S::mapped_type, false, false, true>;
};

template<typename S>
struct representation_of<generation_map_decl, S>
{
    using type = repr::IndexMap<typename S::key_type, typename S::mapped_type, true>;
};

template<typename S>
struct representation_of<stable_generation_map_decl, S>
{
    using type = repr::IndexMap<typename S::key_type, typename S::mapped_type, true, false, true>;
};

template<typename S>
struct representation_of<thread_safe_generation_map_decl, S>
{
    using type = repr::IndexMap<typename S::key_type, typename S::mapped_type, true, true>;
};

}  // namespace urd::detail
