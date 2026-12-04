// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <atomic>
#include <cstdint>
#include <sched.h>

namespace urd::repr
{
namespace detail
{
/// Pauses 1, 2, 4, ..., 16 times, then yields to the scheduler.
class SpinBackoff
{
    static constexpr std::int32_t LOOPS_BEFORE_YIELD = 16;
    std::int32_t m_count = 1;

public:
    void reset() noexcept { m_count = 1; }

    void pause() noexcept
    {
        if (m_count <= LOOPS_BEFORE_YIELD)
        {
            for (auto i = m_count; i > 0; --i)
            {
#if defined(__x86_64__) || defined(__i386__)
                __builtin_ia32_pause();
#elif defined(__aarch64__) || defined(__ARM_ARCH_7A__)
                __asm__ __volatile__("isb sy" ::: "memory");
#else
                sched_yield();
#endif
            }
            m_count *= 2;
        }
        else
        {
            sched_yield();
        }
    }
};
}  // namespace detail
}  // namespace urd::repr
