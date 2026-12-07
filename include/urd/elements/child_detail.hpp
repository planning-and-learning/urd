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
struct child_forms;

template<InternedKind T, typename C, typename K>
struct child_forms<T, C, K>
{
    using type = std::variant<K, built_child<T, C>>;
};

template<BuilderOnlyKind T, typename C, typename K>
struct child_forms<T, C, K>
{
    using type = std::variant<built_child<T, C>>;
};

template<typename B>
inline constexpr bool child_type = false;
template<typename U, typename C, typename K>
inline constexpr bool child_type<basic_child<U, C, K>> = true;

/// The views a child of kind T, read through C, its key K, resolves to: an interned kind's its key's view or its
/// builder's; a builder-only kind's its builder's.
template<typename T, typename C, typename K>
struct child_views;

template<InternedKind T, typename C, typename K>
struct child_views<T, C, K>
{
    using type = std::variant<index_view<T, C, K>, borrowed_view<T, C, builder<T, C>>>;
};

template<BuilderOnlyKind T, typename C, typename K>
struct child_views<T, C, K>
{
    using type = std::variant<borrowed_view<T, C, builder<T, C>>>;
};

/// Whether a record or a builder R holds its whole key in its member `index` (a kind numbered by its store: not a
/// row's, whose key has its relation's part too).
template<typename R>
concept HoldsWholeKey = HoldsIndexOf<R, key_t<kind_of_t<R>>>;

template<typename R>
inline constexpr bool is_child_view = false;
template<typename T, typename C, typename K>
inline constexpr bool is_child_view<child_view<T, C, K>> = true;

template<typename R>
inline constexpr bool is_std_variant_of_views = false;
template<View... Vs>
inline constexpr bool is_std_variant_of_views<std::variant<Vs...>> = true;

/// Whether R reads one element: a view, a child's variant of views, or a child view.
template<typename R>
concept Reading = View<R> || is_std_variant_of_views<R> || is_child_view<R>;

/// The kind a reading reads, the context it reads it through, and the key it names it by (void where it names none: a
/// builder's view).
template<typename R>
struct reading_traits;

template<View R>
struct reading_traits<R>
{
    using kind = typename view_kind<R>::type;
    using context = view_context_t<R>;
    using key = void;
};

template<typename T, typename C, typename K>
struct reading_traits<index_view<T, C, K>>
{
    using kind = T;
    using context = C;
    using key = K;
};

template<View V, View... Vs>
struct reading_traits<std::variant<V, Vs...>> : reading_traits<V>
{
};

template<typename T, typename C, typename K>
struct reading_traits<child_view<T, C, K>>
{
    using kind = T;
    using context = C;
    using key = K;
};

/// The key readings Rs name their kind by: the first one's that names one, else the kind's.
template<typename... Rs>
using reading_key_t =
    boost::mp11::mp_eval_if_c<boost::mp11::mp_empty<boost::mp11::mp_remove<boost::mp11::mp_list<typename reading_traits<Rs>::key...>, void>>::value,
                              key_t<typename reading_traits<boost::mp11::mp_front<boost::mp11::mp_list<Rs...>>>::kind>,
                              boost::mp11::mp_front,
                              boost::mp11::mp_remove<boost::mp11::mp_list<typename reading_traits<Rs>::key...>, void>>;

/// The type that unifies what the forms of a child give for one of their members (Rs, one per form): their type where
/// all give the same; the child view of the kind where all read elements of one kind through one context; an optional of the unified
/// value where all give optionals; the child range of the unified element where all give ranges.
template<typename... Rs>
struct unified;

template<typename R, typename... Rs>
    requires(std::same_as<R, Rs> && ...)
struct unified<R, Rs...>
{
    using type = R;
};

template<typename R, typename... Rs>
    requires(!(std::same_as<R, Rs> && ...)) && Reading<R> && (Reading<Rs> && ...)
            && (std::same_as<typename reading_traits<R>::kind, typename reading_traits<Rs>::kind> && ...)
            && (std::same_as<typename reading_traits<R>::context, typename reading_traits<Rs>::context> && ...)
struct unified<R, Rs...>
{
    using type = child_view<typename reading_traits<R>::kind, typename reading_traits<R>::context, reading_key_t<R, Rs...>>;
};

template<typename R, typename... Rs>
    requires(!(std::same_as<R, Rs> && ...)) && StdOptional<R> && (StdOptional<Rs> && ...)
struct unified<R, Rs...>
{
    using type = std::optional<typename unified<typename R::value_type, typename Rs::value_type...>::type>;
};

template<typename R, typename... Rs>
    requires(!(std::same_as<R, Rs> && ...)) && (!Reading<R>) && (!StdOptional<R>)
            && std::ranges::forward_range<const R> && (std::ranges::forward_range<const Rs> && ...)
struct unified<R, Rs...>
{
    using element = typename unified<std::ranges::range_value_t<const R>, std::ranges::range_value_t<const Rs>...>::type;
    using type = boost::mp11::mp_apply<child_range, boost::mp11::mp_push_front<boost::mp11::mp_unique<boost::mp11::mp_list<R, Rs...>>, element>>;
};

template<typename R, typename... Rs>
    requires(!(std::same_as<R, Rs> && ...)) && (!Reading<R>) && StdVariant<R> && ((StdVariant<Rs> && !Reading<Rs>) && ...)
            && ((std::variant_size_v<R> == std::variant_size_v<Rs>) && ...)
struct unified<R, Rs...>
{
    template<std::size_t I>
    using at = typename unified<std::variant_alternative_t<I, R>, std::variant_alternative_t<I, Rs>...>::type;

    using type = typename decltype([]<std::size_t... I>(std::index_sequence<I...>)
                                   { return std::type_identity<std::variant<at<I>...>> {}; }(std::make_index_sequence<std::variant_size_v<R>> {}))::type;
};

/// What a child range holds of one form's result R: a range the form gives by reference (a field it holds), referred
/// to (std::ranges::ref_view: reading a member copies nothing); any other result as its value.
template<typename R>
struct held_result
{
    using type = std::remove_cvref_t<R>;
};

template<typename R>
    requires std::is_lvalue_reference_v<R> && (!Reading<std::remove_cvref_t<R>>) && (!StdOptional<std::remove_cvref_t<R>>)
             && (!StdVariant<std::remove_cvref_t<R>>) && std::ranges::forward_range<const std::remove_reference_t<R>>
struct held_result<R>
{
    using type = std::ranges::ref_view<const std::remove_reference_t<R>>;
};

template<typename R>
using held_result_t = typename held_result<R>::type;

/// The unified type of the forms' results Rs (a struct: an alias expanding a pack into held_result_t is not one mp11 can
/// apply).
template<typename... Rs>
struct unified_of
{
    using type = typename unified<held_result_t<Rs>...>::type;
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
        if constexpr (View<Result>)
            return U(typename U::form_type(std::in_place_type<Result>, std::forward<R>(result)));
        else if constexpr (is_child_view<Result>)
            return std::visit([](const auto& view) { return U(typename U::form_type(std::in_place_type<std::remove_cvref_t<decltype(view)>>, view)); },
                              result.form());
        else
            return std::visit([](const auto& view) { return U(typename U::form_type(std::in_place_type<std::remove_cvref_t<decltype(view)>>, view)); }, result);
    }
    else if constexpr (StdOptional<U>)
        return result.has_value() ? U(detail::unify<typename U::value_type>(*std::forward<R>(result))) : U();
    else if constexpr (StdVariant<U>)
    {
        // A variant value (not a child): its alternative unified, at the same position.
        auto unified_value = std::optional<U>();
        [&]<std::size_t... I>(std::index_sequence<I...>)
        {
            ((result.index() == I ? (unified_value.emplace(std::in_place_index<I>, detail::unify<std::variant_alternative_t<I, U>>(std::get<I>(result))), 0) :
                                    0),
             ...);
        }(std::make_index_sequence<std::variant_size_v<U>> {});
        return std::move(*unified_value);
    }
    else if constexpr (std::same_as<held_result_t<R&&>, Result>)
        return U(typename U::form_type(std::in_place_type<Result>, std::forward<R>(result)));
    else
        return U(typename U::form_type(std::in_place_type<held_result_t<R&&>>, std::ranges::ref_view(result)));
}

/// The position of the field whose member is Member among record R's fields.
template<typename R, auto Member>
consteval std::size_t field_position()
{
    return []<typename... Fs>(Fields<Fs...> /*fields*/)
    {
        auto position = std::size_t { 0 };
        auto found = sizeof...(Fs);
        (
            [&]
            {
                if constexpr (std::same_as<std::remove_cv_t<decltype(Fs::member)>, std::remove_cv_t<decltype(Member)>>)
                    if (Fs::member == Member)
                        found = position;
                ++position;
            }(),
            ...);
        return found;
    }(R::fields());
}

/// The number of record R's fields.
template<typename R>
consteval std::size_t field_count()
{
    return []<typename... Fs>(Fields<Fs...> /*fields*/) { return sizeof...(Fs); }(R::fields());
}

/// The member of the field at Position among record R's fields.
template<typename R, std::size_t Position>
consteval auto field_member()
{
    return []<typename... Fs>(Fields<Fs...> /*fields*/) { return boost::mp11::mp_at_c<boost::mp11::mp_list<Fs...>, Position>::member; }(R::fields());
}

/// What each view of the variant Forms gives for the field at Position of its record.
template<typename Forms, std::size_t Position>
struct member_results;

template<typename... Vs, std::size_t Position>
struct member_results<std::variant<Vs...>, Position>
{
    using type = boost::mp11::mp_list<decltype(std::declval<const Vs&>().template member<field_member<record_of<Vs>, Position>()>())...>;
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
