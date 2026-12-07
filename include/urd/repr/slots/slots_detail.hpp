// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/equal_to.hpp"
#include "urd/elements/hash.hpp"
#include "urd/elements/index.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/memory.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/containers/segmented_vector.hpp"
#include "urd/repr/containers/spin_mutex.hpp"
#include "urd/repr/slots/slots_fwd.hpp"
#include "urd/traits.hpp"

#include <atomic>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <gtl/phmap.hpp>
#include <limits>
#include <memory>
#include <memory_resource>
#include <mutex>
#include <type_traits>
#include <utility>
#include <vector>

namespace urd::detail
{

template<typename S>
struct representation_of<slot_vector_decl, S>
{
    using type = repr::SlotVector<typename S::element_type, false, typename S::slot_key_type>;
};

template<typename S>
struct representation_of<thread_safe_slot_vector_decl, S>
{
    using type = repr::SlotVector<typename S::element_type, true>;
};

}  // namespace urd::detail
