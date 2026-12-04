// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

namespace urd
{

/// A Store: a data structure described by its kind and properties (urd/store.hpp).
template<typename Kind, typename... Tags>
class Store;

/// Whether T is a Store. Known from its name alone, so that what a Store is as an element or a row (its facts, held_as)
/// is read from its request and never by completing it: a Store's container is defined only where the Store is held,
/// not where it is named as another Store's element.
template<typename T>
inline constexpr bool is_store = false;

}  // namespace urd
