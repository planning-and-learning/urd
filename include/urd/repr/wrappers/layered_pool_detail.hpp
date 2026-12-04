// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/access.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/index.hpp"
#include "urd/elements/prehashed.hpp"
#include "urd/memory.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/pools/pools_fwd.hpp"
#include "urd/repr/records/records_fwd.hpp"
#include "urd/repr/slots/slots_fwd.hpp"
#include "urd/repr/wrappers/layered_fwd.hpp"
#include "urd/traits.hpp"
#include <algorithm>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace urd::repr
{
namespace detail
{

template<typename R>
struct write_of
{
    using type = void;
};

template<typename R>
concept NamesWriteType = requires { typename R::write_type; };

template<NamesWriteType R>
struct write_of<R>
{
    using type = typename R::write_type;
};

template<typename R>
struct row_builder_of
{
    using type = void;
};

template<NamesRowBuilder R>
struct row_builder_of<R>
{
    using type = typename R::row_builder_type;
};

}  // namespace detail
}  // namespace urd::repr

namespace urd::repr
{
namespace detail
{
/// Whether a pool R was built with a bit width (width()).
template<typename R>
concept HasWidth = requires(const R& pool) { pool.width(); };

/// Whether a pool R was built with column widths (column_widths()).
template<typename R>
concept HasColumnWidths = requires(const R& pool) { pool.column_widths(); };

/// Whether a pool R inserts and finds a row by its hashed elements (prehashed<Elements>).
template<typename R, typename Elements>
concept InsertsPrehashed = requires(R& pool, const prehashed<Elements>& key) { pool.insert(key); };

template<typename R, typename Elements>
concept FindsPrehashed = requires(const R& pool, const prehashed<Elements>& key) { pool.find(key); };

/// Whether a pool R inserts a row with its hash by the one thread that uses it (insert(key, exclusive_write)).
template<typename R, typename Elements>
concept InsertsExclusive = requires(R& pool, const prehashed<Elements>& key) { pool.insert(key, exclusive_write); };

/// Whether a pool R finds `key` without read locks (find(key, frozen_read)), as a parent layer is read.
template<typename R, typename K>
concept ReadsFrozen = requires(const R& pool, const K& key) { pool.find(key, frozen_read); };

/// Whether a pool R inserts a row as another row with some of its elements written (insert(base, writes)).
template<typename R, typename Handle, typename Write>
concept InsertsWrites = requires(R& pool, Handle base, std::span<const Write> writes) { pool.insert(base, writes); };
}  // namespace detail
}  // namespace urd::repr

namespace urd::detail
{

/// Over its part's container for the request.
template<typename Part, typename S>
struct representation_of<layered_decl<Part, true>, S>
{
    using type = repr::LayeredPool<typename representation_of<Part, S>::type>;
};

}  // namespace urd::detail
