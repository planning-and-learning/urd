// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/tag.hpp"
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
namespace detail
{

template<typename List>
inline constexpr std::array<tag, 0> tags_array {};
template<typename... Tags>
inline constexpr std::array<tag, sizeof...(Tags)> tags_array<boost::mp11::mp_list<Tags...>> { tag(Tags::value)... };

template<typename List>
consteval tag_list tag_list_of()
{ return { tags_array<List>.data(), std::to_address(tags_array<List>.end()) }; }

}  // namespace detail
}  // namespace urd

namespace urd
{
namespace detail
{

/// Whether answer `have` is at least `want`, both of category `of`.
constexpr bool at_least(const category_table* of, std::uint8_t have, std::uint8_t want) { return of->at_least[have][want]; }

constexpr bool at_least(tag have, tag want) { return have.in == want.in && have.role == want.role && at_least(have.in, have.answer, want.answer); }

/// The most categories one set answers.
inline constexpr std::size_t most_categories = 64;

/// At most N values, in the order they were put: the storage of the small lists urd computes with (property_set, with
/// its own lookup and equality on top; the entries serving a request, urd/registry/scan.hpp).
template<typename T, std::size_t N>
struct fixed_list
{
    std::array<T, N> held {};
    std::size_t count = 0;

    [[nodiscard]] constexpr auto begin() const { return held.begin(); }

    [[nodiscard]] constexpr auto end() const { return std::next(held.begin(), static_cast<std::ptrdiff_t>(count)); }

    [[nodiscard]] constexpr auto begin() { return held.begin(); }

    [[nodiscard]] constexpr auto end() { return std::next(held.begin(), static_cast<std::ptrdiff_t>(count)); }

    /// Appends `value`; past N, constant evaluation fails (raise its N: most_categories for a property_set).
    constexpr T& push(const T& value)
    {
        if (count == N)
            throw "urd: a fixed_list holds more than its most (most_categories for a property_set)";
        held[count] = value;
        return held[count++];
    }

    /// Removes the value at `at`, keeping the order of the others.
    constexpr void erase(auto at)
    {
        std::move(std::next(at), end(), at);
        held[--count] = T {};
    }

    template<typename F>
    constexpr void for_each(F f) const
    { std::ranges::for_each(*this, f); }
};

/// The properties of something, as a value: the answers it holds beyond none, one per category, in the order they
/// were put. Equal properties are equal values, whatever that order.
struct property_set : fixed_list<tag, most_categories>
{
    /// Nothing said: every category at none.
    static constexpr property_set roots() { return {}; }

    /// The given tags (any category's answers: order::sorted, …), at most one per category, the others at none.
    static constexpr property_set of(std::initializer_list<tag> stated)
    {
        auto result = roots();
        for (const auto each : stated)
            result.put(each);
        return result;
    }

    /// The tag held in category `of` about the Store itself, or about role `role` (its none where it holds none).
    [[nodiscard]] constexpr tag in(const category_table* of, const role_info* role = nullptr) const
    {
        const auto found = std::ranges::find_if(*this, [of, role](tag each) { return each.in == of && each.role == role; });
        return found != end() ? *found : tag { of, 0, role };
    }

    /// The answer held in the category of enum E.
    template<category_enum E>
    [[nodiscard]] constexpr E get() const
    { return static_cast<E>(in(urd::category<E>) .answer); }

    /// Whether the tag held in `of`'s category is at least `of`.
    [[nodiscard]] constexpr bool has(tag of) const { return at_least(of.in, in(of.in, of.role).answer, of.answer); }

    /// Whether any of its tags about the Store itself says Field (a flag of urd::answer_says: &answer_says::stops_growth,
    /// …).
    template<auto Field>
    [[nodiscard]] constexpr bool any_says() const
    {
        return std::ranges::any_of(*this, [](tag each) { return each.role == nullptr && each.in->says[each.answer].*Field; });
    }

    /// Calls f on every tag its tags about the Store itself list in Field (a per-answer list of detail::category_table:
    /// implies, promises, …).
    template<auto Field, typename F>
    constexpr void for_each_listed(F f) const
    {
        for (const tag each : *this)
            if (each.role == nullptr)
                for (const tag listed : (each.in->*Field)[each.answer])
                    f(listed);
    }

    /// Holds `of` in its category (about its role), replacing what was there (none: nothing).
    constexpr property_set& put(tag of)
    {
        const auto found = std::ranges::find_if(*this, [of](tag each) { return each.in == of.in && each.role == of.role; });
        if (found == end())
        {
            if (of.answer != 0)
                push(of);
        }
        else if (of.answer != 0)
            *found = of;
        else
            erase(found);
        return *this;
    }

    friend constexpr bool operator==(const property_set& lhs, const property_set& rhs)
    {
        return lhs.count == rhs.count && std::ranges::all_of(lhs, [&rhs](tag each) { return rhs.in(each.in, each.role) == each; });
    }
};

/// Whether `have` provides what `want` asks for in `asked`'s category: at least it; exactly it where the category
/// declares itself exact (urd/tags.hpp); anything for a category only a request answers.
constexpr bool provided(const property_set& have, tag asked)
{ return asked.in->request_only || (asked.in->exact ? have.in(asked.in, asked.role) == asked : have.has(asked)); }

/// Whether `have` answers `given`'s exact category where `want` leaves it open: the request must state that answer.
constexpr bool unasked(const property_set& want, tag given) { return given.in->exact && !given.in->request_only && want.in(given.in, given.role).answer == 0; }

/// What `want` asks for that `have` does not provide.
constexpr property_set lacking(const property_set& have, const property_set& want)
{
    auto result = property_set::roots();
    want.for_each(
        [&](tag asked)
        {
            if (!provided(have, asked))
                result.put(asked);
        });
    return result;
}

/// The answers `have` gives in exact categories that `want` leaves open.
constexpr property_set unasked_of(const property_set& have, const property_set& want)
{
    auto result = property_set::roots();
    have.for_each(
        [&](tag given)
        {
            if (unasked(want, given))
                result.put(given);
        });
    return result;
}

/// The promises in `needed` that `stated` does not make.
constexpr property_set unpromised(const property_set& stated, const property_set& needed)
{
    auto result = property_set::roots();
    needed.for_each(
        [&](tag each)
        {
            if (!stated.has(each))
                result.put(each);
        });
    return result;
}

/// Whether `have` provides, in every category a container declares, what `want` asks for, and answers no exact
/// category `want` leaves open (lacking and unasked_of, as bools that stop at the first miss).
constexpr bool satisfies(const property_set& have, const property_set& want)
{
    return std::ranges::all_of(want, [&have](tag asked) { return provided(have, asked); })
           && std::ranges::none_of(have, [&want](tag given) { return unasked(want, given); });
}

/// Whether a request that holds `stated` makes every promise in `needed` (unpromised, as a bool).
constexpr bool promises(const property_set& stated, const property_set& needed)
{
    return std::ranges::all_of(needed, [&stated](tag each) { return stated.has(each); });
}

/// What a container that holds `declared` asks of the request in turn: the tags it holds that declare themselves
/// demanded (urd/tags.hpp: dense).
constexpr property_set demands_of(const property_set& declared)
{
    auto result = property_set::roots();
    declared.for_each(
        [&result](tag each)
        {
            if (each.in->says[each.answer].demanded)
                result.put(each);
        });
    return result;
}

/// `base` with every tag of `listed` (a range of tags, or a braced list) put in its category.
constexpr property_set with(property_set base, const auto& listed)
{
    for (const auto each : listed)
        base.put(each);
    return base;
}

constexpr property_set with(property_set base, std::initializer_list<tag> listed) { return with(base, std::span<const tag>(listed.begin(), listed.size())); }

template<typename P>
concept a_tag = requires {
    typename P::root;
    { P::value } -> std::convertible_to<tag>;
};

}  // namespace detail
}  // namespace urd
