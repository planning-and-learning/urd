// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The machinery behind urd/elements/child.hpp. Only urd's own headers include it.

#pragma once

#include "urd/elements/concepts.hpp"
#include "urd/elements/handle.hpp"
#include "urd/elements/index.hpp"
#include "urd/elements/less.hpp"
#include "urd/elements/view_decl.hpp"

#include <boost/mp11/algorithm.hpp>
#include <boost/mp11/bind.hpp>
#include <boost/mp11/list.hpp>
#include <compare>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <variant>

namespace urd
{
/// A child's builder, owned through its handle (urd::handle: from a pool, or make_owned).
template<typename T, typename C>
using built_child = handle<builder<T, C>>;

// Defined in urd/elements/child.hpp.
template<DeclaresStorage T, typename C, std::regular K>
class basic_child;

template<DeclaresStorage T, typename C, std::regular K>
class child_view;

template<typename E, typename... Rs>
class child_range;

namespace detail
{
/// What a child of kind T holds, by what its tag declares (DeclaresStorage): an interned kind's child its key K or a
/// builder; a builder-only kind's a builder.
template<typename T, typename C, typename K>
using child_forms_t = std::conditional_t<InternedKind<T>, std::variant<K, built_child<T, C>>, std::variant<built_child<T, C>>>;

template<typename B>
inline constexpr bool child_type = false;
template<typename U, typename C, typename K>
inline constexpr bool child_type<basic_child<U, C, K>> = true;

/// The views a child of kind T, read through C, its key K, resolves to: an interned kind's its key's view or its
/// builder's; a builder-only kind's its builder's.
template<typename T, typename C, typename K>
using child_views_t = std::
    conditional_t<InternedKind<T>, std::variant<index_view<T, C, K>, borrowed_view<T, C, builder<T, C>>>, std::variant<borrowed_view<T, C, builder<T, C>>>>;

/// Whether a record or a builder R holds its whole key in its member `index` (a kind numbered by its store: not a
/// row's, whose key has its relation's part too).
template<typename R>
concept HoldsWholeKey = HoldsIndexOf<R, key_t<kind_of_t<R>>>;

/// The index of a builder that has been interned; std::invalid_argument where it has none yet. Whoever expects none reads
/// the member itself.
template<HoldsWholeKey R>
[[nodiscard]] key_t<kind_of_t<R>> interned_index(const R& built)
{
    if (built.index.is_none())
        throw std::invalid_argument("index(): the builder is not interned (it has no index yet)");
    return built.index;
}

template<typename R>
inline constexpr bool is_child_view = false;
template<typename T, typename C, typename K>
inline constexpr bool is_child_view<child_view<T, C, K>> = true;

template<typename R>
inline constexpr bool is_std_variant_of_views = false;
template<View V, View... Vs>
inline constexpr bool is_std_variant_of_views<std::variant<V, Vs...>> = (std::same_as<view_kind_t<V>, view_kind_t<Vs>> && ...);

/// Whether R reads one element: a view, a child view, or a resolved child (the variant of the views of the forms of
/// one kind): what urd::visit_view takes.
template<typename R>
concept Reading = View<R> || is_std_variant_of_views<R> || is_child_view<R>;

/// The view a reading reads through: itself, or a variant's first alternative (its alternatives read one kind through
/// one context).
template<typename R>
using reading_view_t = boost::mp11::mp_eval_if_c<!is_std_variant_of_views<R>, R, boost::mp11::mp_front, R>;

/// Whether a view names its element by a key (an index view, a child view; not a builder's view).
template<typename V>
using names_key = boost::mp11::mp_bool<requires { typename V::key_type; }>;

template<typename V>
using key_type_of = typename V::key_type;

/// The key readings Rs name their kind by: the first one's that names one, else the kind's.
template<typename R, typename... Rs>
using reading_key_t = boost::mp11::mp_front<boost::mp11::mp_push_back<
    boost::mp11::mp_transform<key_type_of, boost::mp11::mp_copy_if<boost::mp11::mp_list<reading_view_t<R>, reading_view_t<Rs>...>, names_key>>,
    key_t<view_kind_t<reading_view_t<R>>>>>;

/// The type that unifies what the forms of a child give for one of their members (Rs, one per form): their type where
/// all give the same; the child view of the kind where all read elements of one kind through one context; an optional of the unified
/// value where all give optionals; the child range of the unified element where all give ranges.
template<typename... Rs>
struct unified;

template<typename... Rs>
using unified_value_t = typename unified<Rs...>::type;

template<typename R, typename... Rs>
    requires(std::same_as<R, Rs> && ...)
struct unified<R, Rs...>
{
    using type = R;
};

template<typename R, typename... Rs>
    requires(!(std::same_as<R, Rs> && ...)) && Reading<R> && (Reading<Rs> && ...)
            && (std::same_as<view_kind_t<reading_view_t<R>>, view_kind_t<reading_view_t<Rs>>> && ...)
            && (std::same_as<view_context_t<reading_view_t<R>>, view_context_t<reading_view_t<Rs>>> && ...)
struct unified<R, Rs...>
{
    using type = child_view<view_kind_t<reading_view_t<R>>, view_context_t<reading_view_t<R>>, reading_key_t<R, Rs...>>;
};

template<typename R, typename... Rs>
    requires(!(std::same_as<R, Rs> && ...)) && StdOptional<R> && (StdOptional<Rs> && ...)
struct unified<R, Rs...>
{
    using type = boost::mp11::mp_transform<unified_value_t, R, Rs...>;
};

template<typename R, typename... Rs>
    requires(!(std::same_as<R, Rs> && ...)) && (!Reading<R>) && (!StdOptional<R>)
            && std::ranges::forward_range<const R> && (std::ranges::forward_range<const Rs> && ...)
struct unified<R, Rs...>
{
    using element = unified_value_t<std::ranges::range_value_t<const R>, std::ranges::range_value_t<const Rs>...>;
    using type = boost::mp11::mp_apply<child_range, boost::mp11::mp_push_front<boost::mp11::mp_unique<boost::mp11::mp_list<R, Rs...>>, element>>;
};

template<typename R, typename... Rs>
    requires(!(std::same_as<R, Rs> && ...)) && (!Reading<R>) && StdVariant<R> && ((StdVariant<Rs> && !Reading<Rs>) && ...)
            && ((std::variant_size_v<R> == std::variant_size_v<Rs>) && ...)
struct unified<R, Rs...>
{
    using type = boost::mp11::mp_transform<unified_value_t, R, Rs...>;
};

/// What a child range holds of one form's result R: a range the form gives by reference (a field it holds), referred
/// to (std::ranges::ref_view: reading a member copies nothing); any other result as its value.
template<typename R>
concept HeldByReference = std::is_lvalue_reference_v<R> && (!Reading<std::remove_cvref_t<R>>) && std::ranges::forward_range<const std::remove_reference_t<R>>;

template<typename R>
using referred_t = std::ranges::ref_view<const std::remove_reference_t<R>>;

template<typename R>
using held_result_t = boost::mp11::mp_eval_if_c<!HeldByReference<R>, std::remove_cvref_t<R>, referred_t, R>;

/// The unified type of the forms' results Rs (a struct: an alias expanding a pack into held_result_t is not one mp11 can
/// apply).
template<typename... Rs>
struct unified_of
{
    using type = unified_value_t<held_result_t<Rs>...>;
};

/// Results of one type (by value or by reference): that type, as it is.
template<typename R, typename... Rs>
    requires(std::same_as<std::remove_cvref_t<R>, std::remove_cvref_t<Rs>> && ...)
struct unified_of<R, Rs...>
{
    using type = std::remove_cvref_t<R>;
};

template<typename... Rs>
using unified_t = typename unified_of<Rs...>::type;

/// What one form gave for a member, as the unified type U.
template<typename U, typename R>
U unify(R&& result)
{
    using Result = std::remove_cvref_t<R>;
    if constexpr (std::same_as<U, Result>)
        return std::forward<R>(result);
    else if constexpr (is_child_view<U>)
    {
        auto as_form = []<typename V>(const V& view) { return U(typename U::form_type(std::in_place_type<V>, view)); };
        if constexpr (View<Result>)
            return as_form(result);
        else if constexpr (is_child_view<Result>)
            return std::visit(as_form, result.form());
        else
            return std::visit(as_form, result);
    }
    else if constexpr (StdOptional<U>)
        return result.has_value() ? U(detail::unify<typename U::value_type>(*std::forward<R>(result))) : U();
    else if constexpr (StdVariant<U>)
        // A variant value (not a child): its alternative unified, at the same position.
        return boost::mp11::mp_with_index<std::variant_size_v<U>>(
            result.index(),
            [&](auto I) { return U(std::in_place_index<I>, detail::unify<std::variant_alternative_t<I, U>>(std::get<I>(result))); });
    else if constexpr (std::same_as<held_result_t<R&&>, Result>)
        return U(typename U::form_type(std::in_place_type<Result>, std::forward<R>(result)));
    else
        return U(typename U::form_type(std::in_place_type<held_result_t<R&&>>, std::ranges::ref_view(result)));
}

template<typename F>
using field_member_value = boost::mp11::mp_value<F::member>;

/// The position of the field whose member is Member among record R's fields (their number where none is): members
/// are the same where their constants are (the same type, the same pointer).
template<typename R, auto Member>
inline constexpr std::size_t field_position =
    boost::mp11::mp_find<boost::mp11::mp_transform<field_member_value, typename R::fields>, boost::mp11::mp_value<Member>>::value;

/// The number of record R's fields.
template<typename R>
inline constexpr std::size_t field_count = boost::mp11::mp_size<typename R::fields>::value;

/// The member of the field at Position among record R's fields.
template<typename R, std::size_t Position>
inline constexpr auto field_member = boost::mp11::mp_at_c<typename R::fields, Position>::member;

/// What a view V reads for its record's member Member (view.member<Member>()).
template<typename V, auto Member>
using view_member_t = decltype(std::declval<const V&>().template member<Member>());

/// What a view V gives for the field at Position of its record (boost::mp11's quoted form: fn).
template<std::size_t Position>
struct member_result
{
    template<typename V>
    using fn = view_member_t<V, field_member<record_of<V>, Position>>;
};

/// The resolution of child Child, whose alternatives are Fs (its variant_type's).
template<typename Child, typename Forms>
struct child_resolution;

template<typename U, typename C, typename K, typename... Fs>
struct child_resolution<basic_child<U, C, K>, std::variant<Fs...>> : variant_resolution<std::variant, Fs...>
{
    using Base = variant_resolution<std::variant, Fs...>;
    using Base::stored;

    template<typename P>
    static auto of(const basic_child<U, C, K>& member, const P& context)
    { return child_view<U, C, K>(Base::of(member, context)); }

    static basic_child<U, C, K> stored(const child_view<U, C, K>& readout) { return Base::stored(readout.form()); }
};

/// Whether a view reads a builder; whether it is an interned view (index_view): the form of a reading that has a key.
template<typename V>
using reads_builder = std::bool_constant<Builder<record_of<V>>>;

template<typename V>
struct is_index_view : std::false_type
{
};

template<typename T, typename C, typename K>
struct is_index_view<index_view<T, C, K>> : std::true_type
{
};

/// The view of the form of a resolved child (urd::child resolved: the variant of the views of its forms) that `Form`
/// picks: std::bad_variant_access where the child holds another form.
template<template<typename> typename Form, View... Vs>
auto form_view(const std::variant<Vs...>& views)
{
    using Views = boost::mp11::mp_list<Vs...>;
    return std::get<boost::mp11::mp_at<Views, boost::mp11::mp_find_if<Views, Form>>>(views);
}
}  // namespace detail
}  // namespace urd
