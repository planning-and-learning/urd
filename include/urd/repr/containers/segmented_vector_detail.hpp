// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The machinery behind urd/repr/containers/segmented_vector.hpp, which the segmented containers share: their locks
// and counters as thread safety asks (plain or atomic), and the geometric layout of their segments. Only urd's own
// headers include it.

#ifndef URD_REPR_CONTAINERS_SEGMENTED_VECTOR_DETAIL_HPP_
#define URD_REPR_CONTAINERS_SEGMENTED_VECTOR_DETAIL_HPP_

#include <atomic>
#include <bit>
#include <concepts>
#include <cstddef>
#include <limits>
#include <mutex>
#include <type_traits>
#include <utility>

namespace urd::repr::detail
{

template<bool ThreadSafe>
class Mutex;

/// No lock: where one thread uses the container.
template<>
class Mutex<false>
{
public:
    void lock() noexcept {}

    void unlock() noexcept {}
};

template<>
class Mutex<true>
{
public:
    Mutex() = default;
    ~Mutex() = default;
    Mutex(const Mutex&) = delete;
    Mutex& operator=(const Mutex&) = delete;

    // Moving requires quiescence; the destination keeps an independent lock.
    Mutex(Mutex&&) noexcept {}

    Mutex& operator=(Mutex&&) noexcept { return *this; }

    void lock() { m_mutex.lock(); }

    void unlock() { m_mutex.unlock(); }

private:
    std::mutex m_mutex;
};

template<bool ThreadSafe, typename Fn>
decltype(auto) with_lock(Mutex<ThreadSafe>& mutex, Fn&& fn)
{
    const std::lock_guard lock(mutex);
    return std::forward<Fn>(fn)();
}

template<bool ThreadSafe>
using Size = std::conditional_t<ThreadSafe, std::atomic_size_t, size_t>;

/// What a Size or a Pointer holds, by how it is held: an atomic is loaded with acquire, anything else read as it is.
template<typename T>
T load(const std::atomic<T>& value) noexcept
{ return value.load(std::memory_order_acquire); }

template<typename T>
T load(const T& value) noexcept
{ return value; }

/// Written likewise: an atomic stored with release, after what it publishes.
template<typename T>
void store(std::atomic<T>& target, std::type_identity_t<T> value) noexcept
{ target.store(value, std::memory_order_release); }

template<typename T>
void store(T& target, std::type_identity_t<T> value) noexcept
{ target = value; }

/// A plain object read where threads may write it: loaded with acquire through std::atomic_ref, else as it is.
template<bool ThreadSafe, typename T>
T load(const T& value) noexcept
{
    if constexpr (ThreadSafe)
        return std::atomic_ref(const_cast<T&>(value))
            .load(std::memory_order_acquire);  // NOLINT(cppcoreguidelines-pro-type-const-cast): C++20 has atomic_ref of non-const objects only
    else
        return value;
}

/// Written where threads may read it: stored with release, after what it publishes.
template<bool ThreadSafe, typename T>
void store(T& target, std::type_identity_t<T> value) noexcept
{
    if constexpr (ThreadSafe)
        std::atomic_ref(target).store(value, std::memory_order_release);
    else
        target = value;
}

template<bool ThreadSafe, typename T>
using Pointer = std::conditional_t<ThreadSafe, std::atomic<T*>, T*>;

template<size_t FirstSegmentSize, std::unsigned_integral Index = size_t>
struct GeometricSegmentLayout
{
    static_assert(std::has_single_bit(FirstSegmentSize));

    static constexpr size_t shift = std::countr_zero(FirstSegmentSize);
    static constexpr size_t max_segments = std::numeric_limits<Index>::digits - shift;

    static constexpr size_t segment_index(Index index) noexcept
    {
        const auto quotient = index >> shift;
        if constexpr (shift == 0)
            return quotient == std::numeric_limits<Index>::max() ? max_segments :
                                                                   static_cast<size_t>(std::bit_width(static_cast<Index>(quotient + Index { 1 })) - 1);
        else
            return static_cast<size_t>(std::bit_width(static_cast<Index>(quotient + Index { 1 })) - 1);
    }

    static constexpr size_t segment_offset(Index index, size_t segment) noexcept
    {
        const auto quotient = index >> shift;
        const auto remainder = index & static_cast<Index>(FirstSegmentSize - 1);
        return (static_cast<size_t>(quotient - ((Index { 1 } << segment) - 1)) << shift) + static_cast<size_t>(remainder);
    }

    static constexpr size_t segment_capacity(size_t segment) noexcept { return FirstSegmentSize << segment; }
};
}  // namespace urd::repr::detail

#endif
