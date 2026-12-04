// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/config.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/hash.hpp"
#include "urd/elements/packed_row.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/repr/containers/bit.hpp"
#include "urd/repr/containers/bit_rows.hpp"
#include <algorithm>
#include <bit>
#include <boost/container/small_vector.hpp>
#include <cassert>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <ranges>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace urd::repr
{
namespace detail
{

/// A random-access iterator over a row's columns, each read as T (row.get<T>(i)); it holds the row, so it outlives
/// the range it came from.
template<bool ThreadSafe, typename T>
class column_iterator
{
public:
    using value_type = T;
    using reference = T;
    using difference_type = std::ptrdiff_t;
    using iterator_category = std::random_access_iterator_tag;
    using iterator_concept = std::random_access_iterator_tag;

    column_iterator() = default;

    column_iterator(const SchemaRow<ThreadSafe>& row, std::size_t pos) noexcept : m_row(row), m_pos(pos) {}

    reference operator*() const { return m_row.template get<T>(m_pos); }

    reference operator[](difference_type n) const { return *(*this + n); }

    column_iterator& operator++() noexcept { return *this += 1; }

    column_iterator operator++(int) noexcept
    {
        auto copy = *this;
        ++*this;
        return copy;
    }

    column_iterator& operator--() noexcept { return *this -= 1; }

    column_iterator operator--(int) noexcept
    {
        auto copy = *this;
        --*this;
        return copy;
    }

    column_iterator& operator+=(difference_type n) noexcept
    {
        m_pos = static_cast<std::size_t>(static_cast<difference_type>(m_pos) + n);
        return *this;
    }

    column_iterator& operator-=(difference_type n) noexcept { return *this += -n; }

    friend column_iterator operator+(column_iterator it, difference_type n) noexcept { return it += n; }

    friend column_iterator operator+(difference_type n, column_iterator it) noexcept { return it += n; }

    friend column_iterator operator-(column_iterator it, difference_type n) noexcept { return it -= n; }

    friend difference_type operator-(const column_iterator& lhs, const column_iterator& rhs) noexcept
    { return static_cast<difference_type>(lhs.m_pos) - static_cast<difference_type>(rhs.m_pos); }

    friend bool operator==(const column_iterator& lhs, const column_iterator& rhs) noexcept { return lhs.m_pos == rhs.m_pos; }

    friend auto operator<=>(const column_iterator& lhs, const column_iterator& rhs) noexcept { return lhs.m_pos <=> rhs.m_pos; }

private:
    SchemaRow<ThreadSafe> m_row;
    std::size_t m_pos = 0;
};

}  // namespace detail
}  // namespace urd::repr
