// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The caster headers of urd/python/ that no round trip of casters_module.cpp uses: included here, so that each is
// compiled, and linted, in a translation unit of the caster module.

#include "urd/python/maps/flat_map.hpp"
#include "urd/python/maps/index_map.hpp"
#include "urd/python/maps/ordered_map.hpp"
#include "urd/python/maps/parallel_hash_map.hpp"
#include "urd/python/packed_row.hpp"
#include "urd/python/values/dense_set.hpp"
#include "urd/python/values/flat_set.hpp"
#include "urd/python/values/parallel_hash_set.hpp"
#include "urd/python/values/sparse_set.hpp"
