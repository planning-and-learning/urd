// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/property_set.hpp"
#include "urd/traits.hpp"

#include <algorithm>
#include <array>
#include <boost/mp11.hpp>
#include <concepts>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string_view>
#include <type_traits>

namespace urd
{
/// The traits of a role (urd/registry/facts.hpp).
template<typename Role>
struct traits_of_role;
}  // namespace urd

namespace urd::detail
{

/// Puts trait Trait into `into` where `holds`.
template<typename Trait>
constexpr void put_trait(property_set& into, bool holds)
{
    if (holds)
        into.put(trait_tag<Trait>);
}
/// What T is held as an element (urd/type_traits_of.hpp): a row, with its tags and its elements' type, or plain.
template<typename T>
struct held_as;

/// What a Store is for a role whose traits are Traits (traits_of_role<Role>::type: roles that share their traits share
/// this), where it answers for itself: `value`, its facts, from its request alone, so that it is never completed to
/// answer. Specialized beside a Store's semantics (urd/store/store_facts.hpp).
template<typename Traits, typename... Args>
struct store_facts;

/// Which traits are asked of the types that play a role: every one. What a container's template arguments make
/// (declaration_of::roles); a request asks only what a container of its kind relies on (urd/registry/select.hpp).
struct every_trait
{
    template<typename Role, typename Trait>
    static consteval bool asks()
    { return true; }
};

/// Whether Asked asks any of Traits of role Role.
template<typename Asked, typename Role, typename... Traits>
consteval bool asks_any(boost::mp11::mp_list<Traits...> /*traits*/)
{ return (Asked::template asks<Role, Traits>() || ...); }

/// Whether Trait holds of Args, where it is asked; where it is not, no, and Trait is never instantiated for them: a
/// type no trait is asked of may be incomplete (a recursive type that holds a sequence of itself).
template<bool Asked>
struct trait_where
{
    template<typename Trait, typename... Args>
    static consteval bool holds()
    { return Trait::template holds<Args...>(); }
};

template<>
struct trait_where<false>
{
    template<typename Trait, typename... Args>
    static consteval bool holds()
    { return false; }
};

/// Whether a store states its facts for itself (store_facts<Traits, Args...>::value).
template<typename Traits, typename... Args>
concept StatesFacts = requires { store_facts<Traits, Args...>::value; };

/// The facts of role Role for the types that play it (Args), about no role: none where an argument is void (a kind
/// without values has no value type) or Asked asks none of the role's traits; a Store's own facts where it answers
/// for itself (store_facts); else the role's traits that are asked and hold (Trait::holds<Args…>()). A role whose
/// facts are something else (a row's own tags) specializes it.
template<typename Role, typename Asked = every_trait>
struct role_facts
{
    template<typename... Args>
    static consteval property_set of()
    {
        using traits = typename traits_of_role<Role>::type;
        if constexpr ((std::is_void_v<Args> || ...) || !asks_any<Asked, Role>(traits {}))
            return property_set::roots();
        else if constexpr (StatesFacts<traits, Args...>)
            return store_facts<traits, Args...>::value;
        else
            return []<typename... Traits>(boost::mp11::mp_list<Traits...> /*traits*/)
            {
                auto result = property_set::roots();
                (put_trait<Traits>(result, trait_where<Asked::template asks<Role, Traits>()>::template holds<Traits, Args...>()), ...);
                return result;
            }(traits {});
    }
};

}  // namespace urd::detail

namespace urd::detail
{

/// The facts of `set`, about role `of` instead.
constexpr property_set about(const role_info* of, const property_set& set)
{
    auto result = property_set::roots();
    set.for_each([&result, of](tag each) { result.put(each.about(of)); });
    return result;
}

/// The facts of `set` about a role (about_role), or about the Store itself (what it states or provides).
constexpr property_set facts_where(const property_set& set, bool about_role)
{
    auto result = property_set::roots();
    set.for_each(
        [&result, about_role](tag each)
        {
            if ((each.role != nullptr) == about_role)
                result.put(each);
        });
    return result;
}

/// The pieces a container's reliance is written in: what a request must state, and per role, traits or tags.
constexpr property_set stated(std::initializer_list<tag> listed) { return property_set::of(listed); }

template<typename Role, typename... Traits>
constexpr property_set traits()
{ return property_set::of({ trait_tag<Traits>.about(role_v<Role>)... }); }

template<typename Role>
constexpr property_set tags(std::initializer_list<tag> listed)
{ return about(role_v<Role>, property_set::of(listed)); }

/// A reliance from its pieces, all facts in one set: relies(stated({ change::monotone }), traits<role::element,
/// trait::can_hash>()).
constexpr property_set relies(const auto&... pieces)
{
    auto result = property_set::roots();
    ((result = with(result, pieces)), ...);
    return result;
}

}  // namespace urd::detail
