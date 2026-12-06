// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef URD_ELEMENTS_HANDLE_DECL_HPP_
#define URD_ELEMENTS_HANDLE_DECL_HPP_

// A record held by its handle, declared: what a declarations header names in an alias (urd/elements/handle.hpp
// defines what gives the record back).

#include <memory>

namespace urd
{

/// What gives a record back to the Store of slots it came from (urd/elements/handle.hpp).
struct release;

/// A record R held by its handle, from a Store of slots of R (Store::make_handle): given back when the handle goes.
template<typename R>
using handle = std::unique_ptr<R, release>;

}  // namespace urd

#endif
