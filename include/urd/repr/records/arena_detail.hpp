// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/concepts.hpp"
#include "urd/elements/index.hpp"
#include "urd/memory.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/containers/byte_arena.hpp"
#include "urd/repr/containers/segmented_vector.hpp"
#include "urd/repr/core/position_iterator.hpp"
#include "urd/repr/records/records.hpp"
#include "urd/repr/records/records_fwd.hpp"
#include "urd/traits.hpp"

#include <cista/mode.h>
#include <cista/serialization.h>
#include <cista/targets/buf.h>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <vector>

namespace urd::detail
{

template<typename S>
struct representation_of<arena_interner_decl, S>
{
    using type = repr::ArenaInterner<typename S::element_type, false, typename S::handle_type>;
};

template<typename S>
struct representation_of<thread_safe_arena_interner_decl, S>
{
    using type = repr::ArenaInterner<typename S::element_type, true, typename S::handle_type>;
};

}  // namespace urd::detail
