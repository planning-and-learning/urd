// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/cost.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/registry/derived.hpp"
#include "urd/repr/core/std_memory.hpp"
#include "urd/traits.hpp"
#include "urd/type_traits_of.hpp"
#include <functional>
#include <set>
#include <unordered_set>

namespace urd
{
namespace detail
{

struct set_decl
{
    static constexpr std::string_view id = "set";
    static constexpr auto headers = header_list<1> { "urd/repr/values/std_set.hpp" };
    using kind = set_kind;
    static constexpr property_set provides =
        property_set::of({ order::sorted, uniqueness::unique, referencing::stable_refs, keys::sparse, memory::reclaims, clearing::proportional_clear });
    static constexpr property_set relies_on = relies(traits<role::order, trait::natural_ordered>());
    static constexpr std::array<tag, 1> gives_elements { memory::reclaims };
    using operation_costs = cost_table<cost_entry<operation::insert, costs::log_n>,
                                       cost_entry<operation::lookup, costs::log_n>,
                                       cost_entry<operation::ordered_lookup, costs::log_n>,
                                       cost_entry<operation::erase, costs::log_n>,
                                       cost_entry<operation::clear, costs::lin_n>,
                                       cost_entry<operation::iterate, costs::lin_n>>;
    static constexpr double words = 5;
    static constexpr std::string_view description = "std::set (balanced tree)";
    static constexpr std::string_view holds = "a node per element; reclaims";
};

template<typename T, typename C, typename A>
struct declaration_of<std::set<T, C, A>>
{
    using declaration = set_decl;
    static constexpr property_set roles = roles_of<urd::set<T>, C>();
};

}  // namespace detail
}  // namespace urd

namespace urd
{
namespace detail
{

struct unordered_set_decl
{
    static constexpr std::string_view id = "unordered_set";
    static constexpr auto headers = header_list<1> { "urd/repr/values/std_set.hpp" };
    using kind = set_kind;
    static constexpr property_set provides = property_set::of({ uniqueness::unique, referencing::stable_refs, keys::sparse, room::reservable });
    static constexpr property_set relies_on = relies(traits<role::element, trait::can_hash>());
    static constexpr std::array<tag, 1> gives_elements { memory::reclaims };
    using operation_costs = cost_table<cost_entry<operation::insert, costs::one_ae>,
                                       cost_entry<operation::lookup, costs::one_e>,
                                       cost_entry<operation::erase, costs::one_e>,
                                       cost_entry<operation::clear, costs::lin_n>,
                                       cost_entry<operation::iterate, costs::lin_n>>;
    static constexpr double words = 4.8;
    static constexpr std::string_view description = "std::unordered_set (hash table)";
    static constexpr std::string_view holds = "a node per element + buckets; stable references";
};

template<typename T, typename H, typename E, typename A>
struct declaration_of<std::unordered_set<T, H, E, A>>
{
    using declaration = unordered_set_decl;
    static constexpr property_set roles = roles_of<urd::set<T>>();
};

}  // namespace detail
}  // namespace urd

namespace urd::detail
{

template<typename S>
struct representation_of<unordered_set_decl, S>
{
    using type = std::unordered_set<typename S::element_type, urd::Hash<typename S::element_type>, urd::EqualTo<typename S::element_type>>;
};

template<typename S>
struct representation_of<set_decl, S>
{
    using type = std::set<typename S::element_type, typename S::order_type>;
};

}  // namespace urd::detail
