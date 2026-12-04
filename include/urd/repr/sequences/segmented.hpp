// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// The segmented vector: its definition, declared with its traits in urd/repr/sequences/segmented_fwd.hpp.

#include "urd/repr/containers/segmented_vector.hpp"
#include "urd/repr/sequences/segmented_detail.hpp"
#include "urd/repr/sequences/segmented_fwd.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/traits.hpp"

template<>
struct urd::include<"urd/repr/sequences/segmented.hpp">
{
};

