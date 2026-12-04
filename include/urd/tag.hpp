// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// A tag: a category (its table) and its answer, what the machinery computes with (urd/property_set.hpp), and the words
// of what is identified by them (a role).

#include "urd/tag_detail.hpp"
#include "urd/tags.hpp"

#include <cstdint>
#include <string_view>

namespace urd
{

/// The words of a thing identified by them, by their address, as a category is by its table: a role, an operation (Of
/// tells them apart, so no role's words pass for an operation's; a type trait is a category, with its table). No number and no list of all of them, so a
/// kind added outside urd adds its own.
template<typename Of>
struct words
{
    std::string_view name;
    std::string_view description;
};

/// The words of T (a struct with its name and description), as Of.
template<typename Of, typename T>
inline constexpr words<Of> words_of { T::name, T::description };

/// A role's words: what of a Store's data a fact is about (its elements, its order, a map's values, its rows; the roles
/// themselves are in urd/registry/facts.hpp).
using role_info = words<struct role_words>;

/// A fact: a category (its table) and its answer, about a role of a Store's data, or about the Store itself (no role:
/// what a request states, what a container provides). From any category's enum (order::sorted, …); what the machinery
/// computes with, while users name the tag types (urd/tags.hpp).
struct tag
{
    const detail::category_table* in = nullptr;  ///< nullptr: no tag
    std::uint8_t answer = 0;                     ///< 0: the category's none
    const role_info* role = nullptr;             ///< nullptr: about the Store itself

    constexpr tag() = default;

    constexpr tag(const detail::category_table* of, std::uint8_t value, const role_info* about_role = nullptr) : in(of), answer(value), role(about_role) {}

    template<category_enum E>
    constexpr tag(E value)  // NOLINT(google-explicit-constructor): every category's answer is a tag
        :
        in(&detail::category_table_v<E>),
        answer(static_cast<std::uint8_t>(value))
    {
    }

    /// This fact, about `of` (a role) instead.
    [[nodiscard]] constexpr tag about(const role_info* of) const { return { in, answer, of }; }

    friend constexpr bool operator==(tag, tag) = default;
};

/// The table of category E.
template<category_enum E>
inline constexpr const detail::category_table* category = &detail::category_table_v<E>;

/// A type trait is a category of its own, answered by the type rather than stated: its none, and itself. Its table is
/// made from the trait (a struct with its name and description), so a trait added outside urd is a category too.
template<typename Trait>
inline constexpr detail::category_table trait_table_v { .name = Trait::name,
                                                        .description = Trait::description,
                                                        .answers = 2,
                                                        .names = { "", Trait::name },
                                                        .at_least = { { { true, false }, { true, true } } } };
using trait_info = detail::category_table;
/// The trait Trait's category, and the fact that a type has it (about no role until put in one).
template<typename Trait>
inline constexpr const trait_info* trait_v = &trait_table_v<Trait>;
template<typename Trait>
inline constexpr tag trait_tag { trait_v<Trait>, 1 };


/// The role Role (a struct with its name and description): what of a Store's data a fact is about (urd/property_set.hpp,
/// tag::role).
template<typename Role>
inline constexpr const role_info* role_v = &words_of<struct role_words, Role>;

}  // namespace urd
