// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/repr/records/records_detail.hpp"
#include "urd/repr/records/records_fwd.hpp"
#include "urd/access.hpp"
#include "urd/elements/index.hpp"
#include "urd/elements/prehashed.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/memory.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/values/indexed.hpp"
#include "urd/traits.hpp"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

namespace urd::repr
{

/// A pool of trivially copyable records, each distinct one once, in an indexed set: a record is its own block of
/// bytes already. With Stable the records lie in segments that never move, so [index] hands out references that
/// hold; thread-safe where ThreadSafe (which needs Stable): lookups without a lock, a new record appended under one.
/// H is the index it hands out (urd::pool<V, H>).
template<typename T, bool ThreadSafe, bool Stable, typename H>
class RecordInterner : public detail::Interner<IndexedSet<T, std::uint32_t, ThreadSafe, Stable>, H>
{
};

/// A pool of values interned whole: the record interner's indexed set for any hashable value, not stored as bytes.
template<typename T, bool ThreadSafe, bool Stable, typename H>
class ValueInterner : public detail::Interner<IndexedSet<T, std::uint32_t, ThreadSafe, Stable>, H>
{
};

}  // namespace urd::repr

template<>
struct urd::include<"urd/repr/records/records.hpp">
{
};

