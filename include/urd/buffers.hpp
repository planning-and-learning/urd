// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// Pools of buffers of any type: what a worker reuses where it would otherwise keep a buffer member per use (a list, a
// copy of a network, a scratch value), next to its pooled builders.

#include "urd/elements/handle.hpp"
#include "urd/kinds.hpp"
#include "urd/repr/slots/slots.hpp"
#include "urd/store.hpp"

#include <concepts>
#include <memory>
#include <typeindex>
#include <unordered_map>
#include <utility>

namespace urd
{

/// One Store of slots per buffer type, made when a buffer of the type is first drawn: a buffer drawn is empty (its
/// clear(), its fields emptied, or else its default: detail::empty_member), keeps the capacity it grew to, and goes back
/// to its pool with its handle. Once each type has had as many buffers drawn at once as a worker needs, drawing
/// allocates nothing. A pool's types are open (a source's own types too), each found by its std::type_index; one
/// BufferPools serves one thread, and must outlive the buffers drawn from it and stay where it is.
class BufferPools
{
public:
    BufferPools() = default;
    BufferPools(const BufferPools&) = delete;
    BufferPools& operator=(const BufferPools&) = delete;
    BufferPools(BufferPools&&) = delete;
    BufferPools& operator=(BufferPools&&) = delete;
    ~BufferPools() = default;

    /// A buffer of T from its pool, empty, its capacity kept.
    template<std::default_initializable T>
    [[nodiscard]] handle<T> draw()
    {
        auto drawn = pool_of<T>().make_handle();
        detail::empty_member(*drawn);
        return drawn;
    }

private:
    struct Pool
    {
        Pool() = default;
        Pool(const Pool&) = delete;
        Pool& operator=(const Pool&) = delete;
        Pool(Pool&&) = delete;
        Pool& operator=(Pool&&) = delete;
        virtual ~Pool() = default;
    };

    template<typename T>
    struct PoolOf final : Pool
    {
        Store<slots<T>> buffers;
    };

    template<typename T>
    Store<slots<T>>& pool_of()
    {
        auto& pool = m_pools[std::type_index(typeid(T))];
        if (!pool)
            pool = std::make_unique<PoolOf<T>>();
        return static_cast<PoolOf<T>&>(*pool).buffers;
    }

    std::unordered_map<std::type_index, std::unique_ptr<Pool>> m_pools;
};

}  // namespace urd
