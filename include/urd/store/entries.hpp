// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/store/types.hpp"

#include <cstddef>

namespace urd::detail::facet
{

/// A map in insertion order: its keys and its values as ranges in that order, and an entry's position.
template<typename Derived, typename R, typename S>
class entries
{
public:
    [[nodiscard]] auto keys() const { return representation().keys(); }

    [[nodiscard]] auto values() const { return representation().values(); }

    /// The position of the entry at `it`; size() for end(), as find gives for an absent key.
    [[nodiscard]] std::size_t position(typename iterator_types<R, S>::const_iterator it) const
    { return static_cast<std::size_t>(it - representation().begin()); }

private:
    [[nodiscard]] const R& representation() const { return store_access::of<Derived>(*this); }
};

}  // namespace urd::detail::facet

namespace urd::detail
{

/// When a Store has this facet: from its spec S.
template<>
struct facet_condition<facet::entries> : facet_defaults
{
    template<typename R, typename S>
    static constexpr bool on()
    { return has<S, insertion_ordered>; }
};

}  // namespace urd::detail
