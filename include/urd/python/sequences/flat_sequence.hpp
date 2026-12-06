// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// Stores represented by urd/repr/sequences/flat_sequence.hpp convert to and from Python (urd/python/caster.hpp).

#include "urd/python/caster.hpp"
#include "urd/repr/sequences/flat_sequence.hpp"

namespace urd::python
{

template<typename T>
inline constexpr bool casts<::cista::offset::vector<T>> = true;

}  // namespace urd::python
