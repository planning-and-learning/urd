// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/concepts.hpp"
#include "urd/elements/less.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/kinds.hpp"
#include "urd/property_set.hpp"
#include "urd/registry/derived.hpp"
#include "urd/registry/facts.hpp"
#include "urd/tags.hpp"
#include "urd/traits.hpp"

#include <concepts>
#include <ranges>
#include <type_traits>

namespace urd::detail
{

/// What T is held as an element: a row (`row`: a Store, with its tags, what it requires, its kind and its elements'
/// type; or a registered container holding elements, the same from its declaration, requiring nothing), or plain.
template<typename T>
struct held_as
{
    static constexpr bool row = false;
    static constexpr property_set properties = property_set::roots();
    static constexpr property_set required = property_set::roots();
    using kind = void;
    using elements = void;
};

template<typename T>
    requires is_store<T>
struct held_as<T>
{
    static constexpr bool row = true;
    static constexpr property_set properties = container_traits<T>::urd_properties;
    static constexpr property_set required = container_traits<T>::required;
    using kind = typename container_traits<T>::kind;
    using elements = typename container_traits<T>::element_type;
};

template<typename T>
    requires(!is_store<T> && declared_container<T> && std::ranges::range<T>)
struct held_as<T>
{
    static constexpr bool row = takes_v<T>;
    static constexpr property_set properties = row ? declaration_t<T>::provides : property_set::roots();
    static constexpr property_set required = property_set::roots();
    using kind = typename declaration_t<T>::kind;
    using elements = std::conditional_t<row, std::ranges::range_value_t<T>, void>;
};

}  // namespace urd::detail

namespace urd::detail
{

/// A row's facts are its own tags (where it is a Store or a registered container), whatever is asked.
template<typename Asked>
struct role_facts<role::row, Asked>
{
    template<typename T>
    static consteval property_set of()
    { return held_as<T>::properties; }
};

/// The facts of the types one role is played by (plays<Role, Args…>), about that role.
template<typename Plays, typename Asked>
struct played_facts;

template<typename Role, typename... Args, typename Asked>
struct played_facts<plays<Role, Args...>, Asked>
{
    static consteval property_set get() { return about(role_v<Role>, role_facts<Role, Asked>::template of<Args...>()); }
};

/// Each role's facts joined in one pack expansion: no lambda is instantiated per request (brokkr's template rules, rule 22).
template<typename Asked, typename... Plays>
consteval property_set played_roles(boost::mp11::mp_list<Plays...> /*played*/)
{
    auto result = property_set::roots();
    ((result = with(result, played_facts<Plays, Asked>::get())), ...);
    return result;
}

/// The facts by role of Data, a kind with its element types (urd::set<K>, …) or a request's spec, ordered by Order:
/// each role its played types (Data::played<Order>: plays<Role, Args…>) have, about that role, of the traits Asked
/// asks. What a container's template arguments make (declaration_of::roles: every trait) and what a request's data is.
template<typename Data, typename Order = Less<typename Data::ordered_type>, typename Asked = every_trait>
consteval property_set roles_of()
{ return detail::played_roles<Asked>(typename Data::template played<Order> {}); }  // qualified: no ADL, which would complete the played types

/// The facts of spec S: what it promises, and its data's facts by role, of the traits Asked asks.
template<typename S, typename Asked>
consteval property_set request_roles()
{ return with(S::promised, roles_of<S, typename S::order_type, Asked>()); }

}  // namespace urd::detail
