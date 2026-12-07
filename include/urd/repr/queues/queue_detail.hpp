// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/less.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/memory.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/core/std_memory.hpp"
#include "urd/repr/queues/queues_fwd.hpp"
#include "urd/traits.hpp"

#include <algorithm>
#include <bit>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

namespace urd::detail
{

template<typename S>
struct representation_of<fifo_decl, S>
{
    using type = repr::Fifo<typename S::element_type>;
};

template<typename S>
struct representation_of<lifo_decl, S>
{
    using type = repr::Lifo<typename S::element_type>;
};

template<typename S>
struct representation_of<heap_decl, S>
{
    using type = repr::Queue<typename S::element_type, repr::leaving::least, typename S::order_type>;
};

}  // namespace urd::detail
