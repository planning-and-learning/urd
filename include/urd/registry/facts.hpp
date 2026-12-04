// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// The tags and type traits by role (property_set) that a request promises and a container relies on: what a Store
// states, and what its data is (urd/type_traits_of.hpp), its elements, order, values and rows. Type traits and roles
// are open, as categories are: each is a struct with its words.

#include "urd/registry/facts_detail.hpp"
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

/// The traits of a role (a struct of the role's), as `using type = boost::mp11::mp_list<Trait…>`: what its facts can be.
/// Specialized once per role, where its traits are defined, each a struct with its words and what it means
/// (`holds<…>()`). A role whose facts are no traits (a row's own tags) has none and specializes detail::role_facts.
template<typename Role>
struct traits_of_role;

}  // namespace urd

namespace urd
{

/// urd's roles; each kind lists those it has (urd/kinds.hpp, roles).
namespace role
{

struct element
{
    static constexpr std::string_view name = "element";
    static constexpr std::string_view description = "what its elements are (a map's keys)";
};

struct order
{
    static constexpr std::string_view name = "order";
    static constexpr std::string_view description = "what its order is";
};

struct mapped
{
    static constexpr std::string_view name = "mapped";
    static constexpr std::string_view description = "what a map's values are";
};

struct row
{
    static constexpr std::string_view name = "row";
    static constexpr std::string_view description = "its elements' own tags, where they are Stores (rows)";
};

struct rows
{
    static constexpr std::string_view name = "rows";
    static constexpr std::string_view description = "what its rows allow";
};

struct row_element
{
    static constexpr std::string_view name = "row_element";
    static constexpr std::string_view description = "what its rows' elements are";
};

}  // namespace role

/// urd's roles: what its tables list (a role added outside urd is a struct like these, in its own list).
using roles = boost::mp11::mp_list<role::element, role::order, role::rows, role::mapped, role::row, role::row_element>;

}  // namespace urd

