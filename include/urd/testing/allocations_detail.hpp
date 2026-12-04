// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <new>

namespace urd::testing
{
namespace detail
{

/// This thread's counts, and whether a Counted counts them.
struct Counters
{
    bool on = false;
    std::int64_t allocations = 0;
    std::int64_t deallocations = 0;
};

inline Counters& counters() noexcept
{
    thread_local constinit Counters instance {};
    return instance;
}

}  // namespace detail
}  // namespace urd::testing
