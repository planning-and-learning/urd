// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef URD_ELEMENTS_CANONICAL_HPP_
#define URD_ELEMENTS_CANONICAL_HPP_

// The canonical form of lists and records: a list sorted (and deduplicated where it holds no element twice), a record
// each field as it promises (urd::field<..., urd::sorted>, and urd::unique), a record held in place canonical itself.
// A kind whose canonical form is more says so by an overload of canonicalize and is_canonical of its own, found by ADL
// through its namespace (a non-template overload, or a more specialized one, takes precedence).

#include "urd/elements/concepts.hpp"
#include "urd/elements/flat.hpp"
#include "urd/tags.hpp"

#include <algorithm>
#include <ranges>
#include <type_traits>

namespace urd
{

/// A stored list (indices, records, variants of them): sorted, and deduplicated where asked.
template<bool Deduplicate = true, typename E>
bool is_canonical(const flat_vector<E>& list)
{
    if (!std::is_sorted(list.begin(), list.end()))
        return false;
    if constexpr (Deduplicate)
        return std::adjacent_find(list.begin(), list.end()) == list.end();
    return true;
}

template<typename T>
bool is_canonical(const flat_optional<T>& /*value*/)
{ return true; }

/// Any sequence that sorts and erases (std::vector, a sequence Store): sorted, and deduplicated where asked.
template<bool Deduplicate = true, typename List>
    requires std::ranges::random_access_range<List> && requires(List& list) { list.erase(list.begin(), list.end()); }
void canonicalize(List& list)
{
    if (!std::is_sorted(list.begin(), list.end()))
        std::sort(list.begin(), list.end());
    if constexpr (Deduplicate)
        list.erase(std::unique(list.begin(), list.end()), list.end());
}

/// The list, canonicalized.
template<bool Deduplicate = true, typename List>
    requires std::ranges::random_access_range<List> && requires(List& list) { list.erase(list.begin(), list.end()); }
List canonicalized(List list)
{
    canonicalize<Deduplicate>(list);
    return list;
}

template<typename T>
void canonicalize(flat_optional<T>& /*value*/)
{
}

template<typename T>
void canonicalize(data<T>& record);

template<typename T>
bool is_canonical(const data<T>& record);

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
    else if constexpr (Record<std::remove_cvref_t<decltype(member)>>)
        canonicalize(member);
}

template<typename Field, typename T>
bool is_canonical_field(const data<T>& record)
{
    const auto& member = record.*Field::member;
    if constexpr (Field::template promises<sorted>)
        return urd::is_canonical<Field::template promises<unique>>(member);
    else if constexpr (Record<std::remove_cvref_t<decltype(member)>>)
        return is_canonical(member);
    else
        return true;
}
}  // namespace detail

/// A record's canonical form: each field as it promises (detail::canonicalize_field), the others as built.
template<typename T>
void canonicalize(data<T>& record)
{
    if constexpr (HasFields<data<T>>)
        [&]<typename... Fs>(Fields<Fs...> /*fields*/) { (detail::canonicalize_field<Fs>(record), ...); }(data<T>::fields());
}

/// Whether a record is in its canonical form (as canonicalize makes it).
template<typename T>
bool is_canonical(const data<T>& record)
{
    if constexpr (HasFields<data<T>>)
        return [&]<typename... Fs>(Fields<Fs...> /*fields*/) { return (detail::is_canonical_field<Fs>(record) && ...); }(data<T>::fields());
    else
        return true;
}

}  // namespace urd

#endif
