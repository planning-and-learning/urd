// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/bits.hpp"
#include "urd/config.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/memory.hpp"
#include "urd/store/types.hpp"
#include "urd/traits.hpp"

#include <cstddef>
#include <cstdint>
#include <numeric>
#include <ranges>
#include <span>
#include <stdexcept>
#include <variant>
#include <vector>

namespace urd::detail
{

/// What urd's own operations on graphs (urd/graphs.hpp) and its graphs of rows reach of a graph of rows of bits, and
/// nothing else does: the row of a vertex in a part (bit i for the part's i-th vertex), and its in-row. The rows are
/// the containers' own, private; this accessor is the one way to them, so that no public interface hands out bits.
struct graph_rows
{
    template<typename Rows>
    [[nodiscard]] static auto row(const Rows& rows, typename Rows::vertex_type v, std::size_t p)
    { return rows.row(v, p); }

    template<typename Rows>
    [[nodiscard]] static auto in_row(const Rows& rows, typename Rows::vertex_type v, std::size_t p)
    { return rows.in_row(v, p); }

    /// Where part p's vertices begin, how many it has, and the sizes of all parts.
    template<typename Rows>
    [[nodiscard]] static std::size_t first_of(const Rows& rows, std::size_t p)
    { return rows.first_of(p); }

    template<typename Rows>
    [[nodiscard]] static std::size_t size_of(const Rows& rows, std::size_t p)
    { return rows.size_of(p); }

    template<typename Rows>
    [[nodiscard]] static std::vector<std::size_t> part_sizes(const Rows& rows)
    { return rows.part_sizes(); }

    /// Makes every vertex of part p adjacent to every vertex of part q, their rows filled.
    template<typename Rows>
    static void connect_parts(Rows& rows, std::size_t p, std::size_t q)
    { rows.connect_parts(p, q); }
};

}  // namespace urd::detail
