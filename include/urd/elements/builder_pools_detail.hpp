// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <boost/mp11.hpp>
#include <cstddef>

namespace urd::detail
{
/// The pool of the builders of T read through context C (a slot store): declared here, defined in
/// builder_pools_impl.hpp.
template<typename T, typename C>
struct builder_pool;

/// A BuilderPools' pool of T, owned by it: one flat base per kind (brokkr's template rules, rule 12), so checking out a
/// builder of T completes T's pool alone.
template<typename T, typename C>
struct builder_pool_at
{
    builder_pool<T, C>* pool = nullptr;
};

/// The I-th kind of a BuilderPools.
template<typename Pools, std::size_t I>
using pooled_type = boost::mp11::mp_at_c<typename Pools::Types, I>;
}  // namespace urd::detail
