// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/bits.hpp"
#include "urd/cost.hpp"
#include "urd/elements/child.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/data.hpp"
#include "urd/elements/flat_containers.hpp"
#include "urd/elements/index.hpp"
#include "urd/elements/out_of_line.hpp"
#include "urd/elements/view.hpp"
#include "urd/indent.hpp"
#include "urd/spec.hpp"
#include "urd/traits.hpp"

#include <array>
#include <boost/mp11.hpp>
#include <concepts>
#include <cstddef>
#include <cstdlib>
#include <cxxabi.h>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeinfo>
#include <utility>
#include <variant>
#include <vector>

namespace urd::detail
{
/// A value as a record's field writes it: an optional as its value or `none`, a variant as its alternative, a string as
/// its characters, a handle as what it holds, a range as `[`, each element written so on a line of its own one level deeper, `]` (`[]` empty), and
/// anything else as fmt writes it.
template<typename V>
std::string field_written(const V& value);
}  // namespace urd::detail

namespace urd
{
/// A record written field by field (urd/format.hpp), which the writers below call.
template<typename T, typename Record, typename Read>
std::string record_written(Read read);

namespace detail
{
template<typename V>
std::string field_written(const V& value)
{
    if constexpr (optional_value<V>)
        return value.has_value() ? field_written(*value) : std::string("none");
    else if constexpr (variant_value<V>)
        return visit([](const auto& alternative) { return field_written(alternative); }, value);
    else if constexpr (std::convertible_to<const V&, std::string_view>)
        return std::string(std::string_view(value));
    else if constexpr (Handle<V>)
        return field_written(*value);  // a child's builder or record, held by its handle (never null)
    else if constexpr (std::ranges::input_range<const V>)
    {
        if (std::ranges::empty(value))
            return "[]";
        auto out = std::string("[");
        {
            const auto deeper = scoped_indent();
            for (const auto& element : value)
                out += new_line() + field_written(element);
        }
        return out + new_line() + "]";
    }
    else
        return fmt::format("{}", value);
}

}  // namespace detail
}  // namespace urd

namespace urd::detail
{

/// Whether field_written writes a V, branch by branch as it does: an optional's value, each of a variant's alternatives,
/// a string, what a handle holds, a range's elements, and anything else where fmt has a formatter for it (a builder kept
/// out of line has one, whose writing decides for its own fields).
template<typename V>
consteval bool field_writable();

template<typename V>
consteval bool alternatives_writable()
{
    if constexpr (DerivedFromStdVariant<V> && !std_variant_type<V>)
        return alternatives_writable<typename V::variant_type>();
    else
        return []<template<typename...> typename U, typename... Ts>(std::type_identity<U<Ts...>> /*variant*/)
        { return (field_writable<Ts>() && ...); }(std::type_identity<V> {});
}

template<typename V>
consteval bool field_writable()
{
    if constexpr (optional_value<V>)
        return field_writable<optional_value_t<V>>();
    else if constexpr (variant_value<V>)
        return alternatives_writable<V>();
    else if constexpr (std::convertible_to<const V&, std::string_view>)
        return true;
    else if constexpr (Handle<V>)
        return field_writable<std::remove_cvref_t<decltype(*std::declval<const V&>())>>();
    else if constexpr (std::ranges::input_range<const V>)
        return field_writable<std::remove_cvref_t<std::ranges::range_reference_t<const V>>>();
    else
        return fmt::is_formattable<V>::value;
}

/// Whether every field of a value with fields V is writable (field_writable), as V holds it.
template<typename V>
consteval bool fields_writable()
{
    return []<typename... Fs>(Fields<Fs...> /*fields*/)
    { return (field_writable<std::remove_cvref_t<decltype(std::declval<const V&>().*Fs::member)>>() && ...); }(V::fields());
}

/// Whether every field of a view V is writable (field_writable), as the view reads it.
template<typename V>
consteval bool view_fields_writable()
{
    return []<typename... Fs>(Fields<Fs...> /*fields*/)
    { return (field_writable<std::remove_cvref_t<decltype(std::declval<const V&>().template member<Fs::member>())>>() && ...); }(record_of<V>::fields());
}

/// The tag a value with fields is named after: T for a record data<T> or a builder builder<T, C>, the value itself otherwise.
template<typename V>
struct named
{
    using type = V;
};

template<typename V>
    requires Record<V> || Builder<V>
struct named<V>
{
    using type = kind_of_t<V>;
};

template<typename V>
using named_t = typename named<V>::type;

/// A view V written as its record (record_written), each field resolved through the view's context.
template<typename V>
struct view_formatter
{
    constexpr auto parse(fmt::format_parse_context& context) { return context.begin(); }

    auto format(const V& view, fmt::format_context& context) const
    {
        return fmt::format_to(
            context.out(),
            "{}",
            record_written<typename V::value_type, record_of<V>>([&]<typename F>() -> decltype(auto) { return view.template member<F::member>(); }));
    }
};

/// A value with fields V (a record, a builder) written as its fields (record_written), under the name of its tag.
template<typename V>
struct fields_formatter
{
    constexpr auto parse(fmt::format_parse_context& context) { return context.begin(); }

    auto format(const V& value, fmt::format_context& context) const
    {
        return fmt::format_to(context.out(), "{}", record_written<named_t<V>, V>([&]<typename F>() -> decltype(auto) { return value.*F::member; }));
    }
};
}  // namespace urd::detail
