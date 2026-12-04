// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/hash.hpp"
#include "urd/elements/prehashed.hpp"
#include "urd/memory.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/core/gtl_memory.hpp"
#include "urd/repr/pools/pools_fwd.hpp"
#include "urd/repr/wrappers/multi_index_fwd.hpp"
#include "urd/traits.hpp"
#include <algorithm>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

namespace urd::repr
{
namespace detail
{

template<typename R>
struct multi_index_write_of
{
    using type = void;
};

template<typename R>
    requires requires { typename R::write_type; }
struct multi_index_write_of<R>
{
    using type = typename R::write_type;
};

template<typename R>
struct multi_index_row_builder_of
{
    using type = void;
};

template<typename R>
    requires requires { typename R::row_builder_type; }
struct multi_index_row_builder_of<R>
{
    using type = typename R::row_builder_type;
};

}  // namespace detail
}  // namespace urd::repr

namespace urd::detail
{

/// Over its part's container for the request.
template<typename Part, typename S>
struct representation_of<multi_indexed_decl<Part>, S>
{
    using type = repr::MultiIndexPool<typename representation_of<Part, S>::type>;
};

}  // namespace urd::detail
