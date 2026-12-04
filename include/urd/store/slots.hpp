// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/repr/slots/slots_fwd.hpp"
#include "urd/store/slots_detail.hpp"
#include "urd/config.hpp"
#include "urd/cost.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/handle.hpp"
#include "urd/store/types.hpp"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <memory_resource>
#include <type_traits>
#include <utility>

namespace urd
{

/// A slot that holds a handle gives the record the handle holds back to its own pool when the slot is given back
/// (reset): a Store of slots of handles shares pooled records (urd::share).
template<typename R>
struct slot_release<handle<R>>
{
    static void release(handle<R>& held) noexcept { held.reset(); }
};

}  // namespace urd

