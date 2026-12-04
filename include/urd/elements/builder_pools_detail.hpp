// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <boost/mp11.hpp>
#include <cstddef>

namespace urd::detail
{
/// The I-th kind of a BuilderPools.
template<typename Pools, std::size_t I>
using pooled_type = boost::mp11::mp_at_c<typename Pools::Types, I>;
}  // namespace urd::detail
