// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/tags.hpp"
#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <ranges>
#include <span>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

namespace urd
{
/// A fact (urd/tag.hpp), which a category's table lists by address.
struct tag;
}  // namespace urd

namespace urd
{
namespace detail
{

/// The most answers a category has, its none included.
inline constexpr std::size_t most_answers = 4;

/// The tags a tag type lists (implies, kept_by_store, promises, later), as tags: a view of a static array of them.
struct tag_list
{
    const tag* first = nullptr;
    const tag* last = nullptr;

    [[nodiscard]] constexpr const tag* begin() const { return first; }

    [[nodiscard]] constexpr const tag* end() const { return last; }
};

/// What the machinery knows of a category, from its tag types (urd/tags.hpp, tags_of): its name (its none's), its
/// answers' names, which answer is at least which (an answer derived from another), whether it is exact, and whether
/// only a request states it; and per answer, what it says (urd::answer_says) and lists (urd::tag_defaults).
struct category_table
{
    std::string_view name;
    std::string_view description;  ///< a type trait's (urd/registry/facts.hpp); a stated category's words are its tags'
    std::uint8_t answers = 0;
    std::array<std::string_view, most_answers> names {};
    std::array<std::array<bool, most_answers>, most_answers> at_least {};
    bool exact = false;
    bool request_only = false;
    /// What each answer says of the Store (urd::answer_says).
    std::array<answer_says, most_answers> says {};
    /// What each answer lists (urd::tag_defaults): what it implies, what the Store keeps itself rather than asks of its
    /// container, what it promises its container, which containers it puts later.
    std::array<tag_list, most_answers> implies {};
    std::array<tag_list, most_answers> kept_by_store {};
    std::array<tag_list, most_answers> promises {};
    std::array<tag_list, most_answers> later {};
};

/// The tags of a type list of tag types (defined once `tag` is, below).
template<typename List>
consteval tag_list tag_list_of();

template<typename Root, typename... Ts>
consteval category_table table_of_tags(boost::mp11::mp_list<Root, Ts...> /*tags*/)
{
    static_assert(sizeof...(Ts) + 1 <= most_answers, "urd: a category has more answers than most_answers");
    static_assert(std::is_same_v<typename Root::root, Root>, "urd: a category's tag types list its none first");
    auto result = category_table { .name = Root::name, .description = {}, .answers = sizeof...(Ts) + 1, .names = { Root::name, Ts::name... } };
    constexpr std::array<std::uint8_t, sizeof...(Ts) + 1> values { static_cast<std::uint8_t>(Root::value), static_cast<std::uint8_t>(Ts::value)... };
    for (std::size_t each = 0; each < values.size(); ++each)
        if (values[each] != each)
            throw "urd: a category's tag types must list its none first, then its answers in the order of its enum";
    std::size_t have = 0;
    const auto row = [&]<typename Have>(std::type_identity<Have> /*have*/)
    {
        result.at_least[have] = { std::is_base_of_v<Root, Have>, std::is_base_of_v<Ts, Have>... };
        result.says[have] = Have::says;
        result.implies[have] = tag_list_of<typename Have::implies>();
        result.kept_by_store[have] = tag_list_of<typename Have::kept_by_store>();
        result.promises[have] = tag_list_of<typename Have::promises>();
        result.later[have] = tag_list_of<typename Have::later>();
        ++have;
    };
    row(std::type_identity<Root> {});
    (row(std::type_identity<Ts> {}), ...);
    result.exact = Root::exact;
    result.request_only = Root::request_only;
    return result;
}

/// The table of the category whose enum is E.
template<category_enum E>
inline constexpr category_table category_table_v = table_of_tags(typename tags_of<E>::type {});

}  // namespace detail
}  // namespace urd
