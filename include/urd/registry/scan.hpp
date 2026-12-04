// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// Choosing a container as constant evaluation: the entries of the request's kind's table (urd/registry/table.hpp)
// whose tags match the request's, the first of them chosen. Matching reads only tags: the container provides what the
// request requires (satisfies), the request's roles promise what the container relies on and demands (promises), and
// nested Stores get what they ask for. Where the request holds a tag that puts some entries later (urd::tag_defaults,
// later), they come after the others.

#include "urd/registry/scan_detail.hpp"
#include "urd/registry/table.hpp"

#include <cstddef>

