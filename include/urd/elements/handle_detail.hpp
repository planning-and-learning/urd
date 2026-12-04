// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The machinery behind urd/elements/handle.hpp. Only urd's own headers include it.

#pragma once

#include "urd/elements/equal_to.hpp"
#include "urd/elements/hash.hpp"

#include <cstdint>
#include <memory>
#include <utility>

namespace urd
{
struct release;

namespace detail
{
template<typename H>
inline constexpr bool handle_type = false;
template<typename R>
inline constexpr bool handle_type<std::unique_ptr<R, release>> = true;

/// Whether H is a handle (urd::handle<R>).
template<typename H>
concept Handle = handle_type<H>;
}  // namespace detail
}  // namespace urd
