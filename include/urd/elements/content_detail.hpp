// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The machinery behind urd/elements/content.hpp. Only urd's own headers include it.

#pragma once

#include "urd/elements/child.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/equal_to.hpp"
#include "urd/elements/equal_to_detail.hpp"
#include "urd/elements/hash.hpp"
#include "urd/elements/hash_detail.hpp"
#include "urd/elements/view_decl.hpp"

#include <boost/mp11.hpp>
#include <concepts>
#include <cstddef>
#include <ranges>
#include <type_traits>
#include <utility>
#include <variant>

namespace urd
{
// Defined in urd/elements/content.hpp: what a child's content is read by.
template<View V>
hash_t hash_content(const V& view);

template<View V, View W>
    requires std::same_as<view_kind_t<V>, view_kind_t<W>>
bool equal_content(const V& lhs, const W& rhs);

namespace detail
{
/// Whether R reads a record by its views: a view, a child view, or a resolved child (the variant of the views of the
/// forms of one kind): what urd::visit_view takes.
template<typename R>
inline constexpr bool is_reading = View<R>;
template<View V, View... Vs>
inline constexpr bool is_reading<std::variant<V, Vs...>> = (std::same_as<view_kind_t<V>, view_kind_t<Vs>> && ...);
template<typename T, typename C, typename K>
inline constexpr bool is_reading<child_view<T, C, K>> = true;

template<typename R>
concept reading = is_reading<std::remove_cvref_t<R>>;

/// Whether R holds readings somewhere: a reading, or an optional, a variant or a range whose values do (what the
/// structural rules take apart, each of what it holds read by content).
template<typename R>
consteval bool holds_reading()
{
    using U = std::remove_cvref_t<R>;
    if constexpr (reading<U>)
        return true;
    else if constexpr (StdOptional<U>)
        return detail::holds_reading<typename U::value_type>();
    // A child (a builder's member: its key or its builder) is read as a child view and holds none.
    else if constexpr (!Child<U> && StdVariant<U>)
        return []<typename... As>(boost::mp11::mp_list<As...> /*alternatives*/)
        { return (detail::holds_reading<As>() || ...); }(boost::mp11::mp_rename<U, boost::mp11::mp_list> {});
    else if constexpr (!Child<U> && std::ranges::input_range<U>)
        return detail::holds_reading<std::ranges::range_value_t<U>>();
    else
        return false;
}

template<typename R>
hash_t hash_reading(const R& read);

template<typename L, typename R>
bool equal_reading(const L& lhs, const R& rhs);

/// The content hash and the content comparison of what a member reads as, as the structural rules take them.
inline constexpr auto hash_read = [](const auto& read) -> hash_t { return detail::hash_reading(read); };
inline constexpr auto equal_read = [](const auto& lhs, const auto& rhs) -> bool { return detail::equal_reading(lhs, rhs); };

/// The content hash of what a member reads as: a reading's the content of the view of its form, an optional, a variant
/// or a range that holds readings by Hash's rule for its shape (hash_detail.hpp), each of what it holds by content, any
/// other value its Hash.
template<typename R>
hash_t hash_reading(const R& read)
{
    if constexpr (reading<R>)
        return urd::visit_view(read, [](const auto& view) { return urd::hash_content(view); });
    else if constexpr (!detail::holds_reading<R>())
        return Hash<std::remove_cvref_t<R>> {}(read);
    else if constexpr (StdOptional<R>)
        return detail::hash_optional(read, hash_read);
    else if constexpr (StdVariant<R>)
        return detail::hash_alternative<std::variant_size_v<R>>(read, hash_read);
    else
        return detail::hash_elements(read, hash_read);
}

/// The content hash of a view's members Ms (its record form's identifying members), combined as Hash combines an
/// identified type's (hash_parts).
template<typename V, auto... Ms>
hash_t hash_read_members(const V& view, Members<Ms...> /*members*/)
{ return detail::hash_parts(hash_read, view.template member<Ms>()...); }

/// Whether what two members read as have equal content: two readings by the views of their forms, two optionals, two
/// variants or two ranges (of different types: a member as two forms read it, or that hold readings) by EqualTo's rule
/// for their shape (equal_to_detail.hpp), each of what they hold by content, values of one type by their EqualTo,
/// others by EqualTo<>.
template<typename L, typename R>
bool equal_reading(const L& lhs, const R& rhs)
{
    if constexpr (reading<L> && reading<R>)
        return urd::visit_view(lhs,
                               [&rhs](const auto& left)
                               { return urd::visit_view(rhs, [&left](const auto& right) { return urd::equal_content(left, right); }); });
    else if constexpr (std::same_as<std::remove_cvref_t<L>, std::remove_cvref_t<R>> && !detail::holds_reading<L>())
        return EqualTo<std::remove_cvref_t<L>> {}(lhs, rhs);
    else if constexpr (StdOptional<L> && StdOptional<R>)
        return detail::equal_optionals(lhs, rhs, equal_read);
    else if constexpr (StdVariant<L> && StdVariant<R>)
    {
        static_assert(std::variant_size_v<L> == std::variant_size_v<R>, "urd::equal_content: the forms of a member hold alternatives in step");
        return detail::equal_alternatives<std::variant_size_v<L>>(lhs, rhs, equal_read);
    }
    else if constexpr (std::ranges::input_range<L> && std::ranges::input_range<R>)
        return std::ranges::equal(lhs, rhs, equal_read);
    else
        return EqualTo<> {}(lhs, rhs);
}

/// Whether two views' members Ms and Ns (their record forms' identifying members, by position) have equal content.
template<typename V, typename W, auto... Ms, auto... Ns>
bool equal_read_members(const V& lhs, const W& rhs, Members<Ms...> /*left*/, Members<Ns...> /*right*/)
{
    static_assert(sizeof...(Ms) == sizeof...(Ns), "urd::equal_content: the forms of a kind have its identifying members, in order");
    return (detail::equal_reading(lhs.template member<Ms>(), rhs.template member<Ns>()) && ...);
}
}  // namespace detail
}  // namespace urd
