// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The machinery behind urd/elements/concepts.hpp. Only urd's own headers include it.

#pragma once

#include "urd/store_decl.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <variant>
#include <vector>

namespace urd
{

// Defined in urd/kinds.hpp: a builder's lists are sequence Stores (SequenceStore). Its default is here, on its first
// declaration, so that a declarations header can name urd::sequence<V> without the kinds.
template<typename V, typename P = std::size_t>
struct sequence;
// Defined in urd/kinds.hpp: a map Store's kind.
template<typename K, typename V>
struct map;
// Defined in urd/tags.hpp: what packs a Store flat.
struct flat;
template<auto... Ms>
struct Members;

template<typename T>
struct data;

template<typename T, typename C>
struct builder;

template<std::size_t N>
struct fixed_string;

namespace detail
{
/// The characters of Head followed by those of each of Parts, null-terminated.
template<fixed_string Head, const auto&... Parts>
struct joined_characters
{
    static constexpr auto characters = []
    {
        constexpr auto head = Head.view();
        auto result = std::array<char, (head.size() + ... + std::string_view(Parts).size()) + 1> {};
        auto out = std::ranges::copy(head, result.begin()).out;
        ((out = std::ranges::copy(std::string_view(Parts), out).out), ...);
        return result;
    }();
};
}  // namespace detail

namespace detail
{
template<typename R>
inline constexpr bool data_record = false;
template<typename T>
inline constexpr bool data_record<data<T>> = true;

template<typename R>
inline constexpr bool record_builder = false;
template<typename T, typename C>
inline constexpr bool record_builder<builder<T, C>> = true;
}  // namespace detail

namespace detail
{
template<typename L>
inline constexpr bool is_members_v = false;
template<auto... Ms>
inline constexpr bool is_members_v<Members<Ms...>> = true;
}  // namespace detail

namespace detail
{
/// The identity of a T named from its members Ms, as a tuple of what each gives of a T (urd::member_read_t): what
/// urd::identity_t is. Named from the members, it instantiates neither urd::identity nor the tuple's values.
template<typename T, typename Ms>
struct identity_of_members;

template<typename T, auto... Ms>
struct identity_of_members<T, Members<Ms...>>
{
    using type = std::tuple<decltype(std::invoke(Ms, std::declval<const T&>()))...>;
};
}  // namespace detail

namespace detail
{
/// A sequence Store, and whether it is packed flat (urd::flat among its tags: a stored record's list).
template<typename T>
inline constexpr bool sequence_store_type = false;
template<typename V, typename P, typename... Tags>
inline constexpr bool sequence_store_type<Store<sequence<V, P>, Tags...>> = !(std::same_as<Tags, flat> || ...);
template<typename T>
inline constexpr bool flat_sequence_store_type = false;
template<typename V, typename P, typename... Tags>
inline constexpr bool flat_sequence_store_type<Store<sequence<V, P>, Tags...>> = (std::same_as<Tags, flat> || ...);

template<typename T>
inline constexpr bool std_optional_type = false;
template<typename E>
inline constexpr bool std_optional_type<std::optional<E>> = true;

template<typename T>
inline constexpr bool std_variant_type = false;
template<typename... Es>
inline constexpr bool std_variant_type<std::variant<Es...>> = true;

/// The std::variant a value derives from, found by deduction (a derived class binds to its base): what a child
/// (urd::child) is read as.
template<typename... Es>
void as_std_variant(const std::variant<Es...>&);

template<typename T>
concept DerivedFromStdVariant = requires(const T& held) { detail::as_std_variant(held); };

}  // namespace detail
}  // namespace urd
