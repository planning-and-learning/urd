// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/memory.hpp"

#include <boost/container/container_fwd.hpp>
#include <cstddef>

namespace urd::detail
{

/// A sorted vector's capacity, and what its elements own.
template<typename Flat>
std::size_t flat_bytes(const Flat& held)
{ return (held.capacity() * sizeof(typename Flat::value_type)) + held_bytes(held); }

}  // namespace urd::detail
