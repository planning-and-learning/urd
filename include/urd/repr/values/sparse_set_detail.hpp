// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/hash.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/memory.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/values/dense_set_fwd.hpp"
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
struct representation_of<sparse_set_decl, S>
{
    using type = repr::SparseSet<typename S::element_type>;
};

template<typename S>
struct representation_of<ordered_sparse_set_decl, S>
{
    using type = repr::SparseSet<typename S::element_type, true>;
};

}  // namespace urd::detail
