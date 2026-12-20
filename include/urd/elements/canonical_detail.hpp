// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The machinery behind urd/elements/canonical.hpp. Only urd's own headers include it.

#pragma once

#include "urd/elements/concepts.hpp"
#include "urd/elements/flat_containers.hpp"
#include "urd/tags.hpp"

#include <algorithm>
#include <ranges>
#include <type_traits>

namespace urd
{
// What canonicalize_field and is_canonical_field call, defined in urd/elements/canonical.hpp.
template<bool Deduplicate, FlatSequenceStore List>
bool is_canonical(const List& list);

template<typename T>
bool is_canonical(const flat_optional<T>& value);

template<typename T>
bool is_canonical(const data<T>& record);

template<bool Deduplicate, typename List>
    requires std::ranges::random_access_range<List> && requires(List& list) { list.erase(list.begin(), list.end()); }
void canonicalize(List& list);

template<typename T>
void canonicalize(flat_optional<T>& value);

template<typename T>
void canonicalize(data<T>& record);

namespace detail
{
/// A field of a record made canonical as the record promises it: sorted, and deduplicated where it promises
/// urd::unique; a record held in place canonical itself (canonicalize, its kind's own where it has one); any other
/// field as it is.
template<typename Field, typename T>
void canonicalize_field(data<T>& record)
{
    auto& member = record.*Field::member;
    if constexpr (Field::template promises<sorted>)
        urd::canonicalize<Field::template promises<unique>>(member);
    else if constexpr (Record<std::remove_cv_t<member_type_t<Field::member>>>)
        canonicalize(member);
}

template<typename Field, typename T>
bool is_canonical_field(const data<T>& record)
{
    const auto& member = record.*Field::member;
    if constexpr (Field::template promises<sorted>)
        return urd::is_canonical<Field::template promises<unique>>(member);
    else if constexpr (Record<std::remove_cv_t<member_type_t<Field::member>>>)
        return is_canonical(member);
    else
        return true;
}
}  // namespace detail
}  // namespace urd
