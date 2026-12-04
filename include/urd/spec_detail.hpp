// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/requirements.hpp"
#include "urd/kinds.hpp"
#include "urd/property_set.hpp"
#include "urd/traits.hpp"
#include <algorithm>
#include <array>
#include <boost/mp11.hpp>
#include <concepts>
#include <cstddef>
#include <initializer_list>
#include <ranges>
#include <type_traits>
#include <utility>
#include <vector>

namespace urd
{
/// A Store's request in canonical form (urd/spec.hpp).
template<typename Kind, typename Compare, typename Key, auto... Answers>
struct spec;

namespace detail
{

/// Whether K is a kind as a request names it: a kind with its element types (urd/kinds.hpp).
template<typename K>
concept a_kind = std::derived_from<K, any_kind> && requires {
    typename K::kind;
    typename K::element_types;
};

/// The first of Tags answering the category whose root is Root (order_by<C>: any_comparison), else void.
template<typename Root, typename... Tags>
struct tag_in
{
    using type = void;
};

template<typename Root, typename Tag, typename... Tags>
struct tag_in<Root, Tag, Tags...> : std::conditional_t<std::is_same_v<typename Tag::root, Root>, std::type_identity<Tag>, tag_in<Root, Tags...>>
{
};

/// The key a request's slots are kept by: its keyed<K>'s K (Keyed), else void.
template<typename Keyed>
struct key_of
{
    using type = typename Keyed::key_type;
};

template<>
struct key_of<void>
{
    using type = void;
};

/// The comparator a request orders by: its order_by<C>'s C (Order), else urd::Less over Ordered (Order is void).
template<typename Order, typename Ordered>
struct comparator_of
{
    using type = typename Order::compare;
};

template<typename Ordered>
struct comparator_of<void, Ordered>
{
    using type = Less<Ordered>;
};

/// Whether an order_by's comparator (Order, or void for none) compares two of Ordered. Without one nothing is asked, so
/// that a Store as an element is not completed to answer.
template<typename Order, typename Ordered>
consteval bool compares()
{
    if constexpr (std::is_void_v<Order>)
        return true;
    else
        return std::strict_weak_order<typename Order::compare, const Ordered&, const Ordered&>;
}

}  // namespace detail
}  // namespace urd

namespace urd
{
namespace detail
{

/// Whether at most one listed tag answers each category.
consteval bool one_per_category(std::initializer_list<tag> listed)
{
    auto seen = property_set::roots();
    for (const auto each : listed)
    {
        if (std::ranges::find(seen, each.in, &tag::in) != seen.end())
            return false;
        seen.push(each);
    }
    return true;
}

/// Whether every tag of `stated` answers a category of Format.
template<category_enum... Es>
consteval bool in_format(request_format<Es...> /*format*/, const property_set& stated)
{
    return std::ranges::all_of(stated, [](tag each) { return ((each.in == urd::category<Es>) || ...); });
}

/// An answer as a list element: none where it says no more than its category's none.
template<auto Answer>
using answer_if_any =
    std::conditional_t<Answer == decltype(Answer) {}, boost::mp11::mp_list<>, boost::mp11::mp_list<std::integral_constant<decltype(Answer), Answer>>>;

/// The answers of Meant beyond none, in the order of Format. One expansion over the format, not a recursion: each step
/// of a recursion is a class instantiation that carries Meant, a property_set, as its argument.
template<property_set Meant, category_enum... Es>
auto answers_of(request_format<Es...> /*format*/) -> boost::mp11::mp_append<boost::mp11::mp_list<>, answer_if_any<Meant.template get<Es>()>...>;

/// The spec of Kind, Compare and Key with these answers.
template<typename Kind, typename Compare, typename Key, typename... Answers>
auto spec_with(boost::mp11::mp_list<Answers...> /*answers*/) -> spec<Kind, Compare, Key, Answers::value...>;

/// Checks a request, its kind and its tags, and turns it into its spec. Each static_assert names what is wrong.
template<typename Kind, typename... Tags>
struct to_spec
{
    static_assert(a_kind<Kind>,
                  "urd::Store: the first argument is the kind, with its element types (set<K>, map<K, V>, …: urd::kinds, "
                  "docs/language/kind.rst)");
    static_assert((a_tag<Tags> && ...),
                  "urd::Store: after the kind, every argument must be an urd tag (sorted, unique, …, order_by<C>, or a "
                  "workload such as small)");
    static_assert(one_per_category({ Tags::value... }),
                  "urd::Store: two properties answer the same question (dense and sparse, frozen and monotone, two "
                  "workloads, …)");

    static constexpr property_set stated = property_set::of({ Tags::value... });
    using kind = typename Kind::kind;
    /// Its order_by<C>, or void; and what it orders by: C, else urd::Less.
    using given = typename tag_in<any_comparison, Tags...>::type;
    using compare = typename comparator_of<given, typename Kind::ordered_type>::type;

    static_assert(compares<given, typename Kind::ordered_type>(),
                  "urd::Store: order_by<C>: C compares two elements (in a map, two keys), as std::set's comparator does; "
                  "urd::by<P> compares by P(element)");

    using format = format_of<kind>;
    static_assert(in_format(format {}, stated),
                  "urd::Store: a property means nothing for this kind of Store: each kind answers the questions of its "
                  "request format (urd/kinds.hpp, format)");
    static_assert(well_formed<kind>(stated),
                  "urd::Store: the request contradicts itself, by its kind's rules (urd/kinds.hpp, well_formed): a "
                  "queue reached neither by fifo, lifo nor by_priority, monotone_priority without by_priority, a "
                  "positional map without multi, or order_by<C> where its kind orders by nothing asked for (a set "
                  "without sorted)");

    static constexpr property_set meant = kind::meaning(stated);
    /// Its keyed<K>'s K, or void.
    using key = typename key_of<typename tag_in<any_keying, Tags...>::type>::type;
    using type = decltype(spec_with<Kind, compare, key>(decltype(answers_of<meant>(format {})) {}));
};

/// Not a tag: among a Store's Tags, it puts the Store over container R instead of the one urd chooses, for the tests
/// and benchmarks that run a Store over each container serving its request. The request is the other Tags (to_spec
/// drops it), and R must serve it (urd/store.hpp).
template<typename R>
struct over
{
};

template<typename T>
inline constexpr bool is_over = false;
template<typename R>
inline constexpr bool is_over<over<R>> = true;
template<typename T>
using is_over_t = boost::mp11::mp_bool<is_over<T>>;

/// The container an over<R> among Tags names, else void.
template<typename... Tags>
struct over_in
{
    using type = void;
};

template<typename R, typename... Tags>
struct over_in<over<R>, Tags...>
{
    using type = R;
};

template<typename T, typename... Tags>
struct over_in<T, Tags...> : over_in<Tags...>
{
};

/// A request with an over<R> is the request without it.
template<typename Kind, typename... Tags>
    requires(is_over<Tags> || ...)
struct to_spec<Kind, Tags...> : boost::mp11::mp_apply<to_spec, boost::mp11::mp_remove_if<boost::mp11::mp_list<Kind, Tags...>, is_over_t>>
{
};

}  // namespace detail
}  // namespace urd
