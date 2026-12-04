// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// What a kind declares of its children (urd/elements/child.hpp): whether it is interned or builder-only, and the
// handle a child's builder is owned through.

#pragma once

#include "urd/elements/concepts.hpp"
#include "urd/elements/handle.hpp"
#include "urd/elements/index.hpp"

#include <concepts>

namespace urd
{
/// A child's builder, owned through its handle (urd::handle: from a pool, or make_owned).
template<typename T, typename C>
using built_child = handle<builder<T, C>>;

/// Whether kind T is interned (its tag declares `using storage = urd::interned;`): stored, referred to by key.
template<typename T>
concept InternedKind = std::same_as<typename T::storage, interned>;

/// Whether kind T is builder-only (its tag declares `using storage = urd::builder_only;`): no record, only a builder.
template<typename T>
concept BuilderOnlyKind = std::same_as<typename T::storage, builder_only>;
}  // namespace urd
