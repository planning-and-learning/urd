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
#include "urd/elements/view.hpp"
#include "urd/indent.hpp"
#include "urd/spec.hpp"
#include "urd/traits.hpp"
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdlib>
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
#include <cxxabi.h>

namespace urd
{
namespace detail
{
/// A value as a record's field writes it: an optional as its value or `none`, a variant as its alternative, a string as
/// its characters, a handle as what it holds, a range as `[`, each element written so on a line of its own one level deeper, `]` (`[]` empty), and
/// anything else as fmt writes it.
template<typename V>
std::string field_written(const V& value);
}  // namespace detail
}  // namespace urd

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

namespace urd
{
namespace detail
{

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
}  // namespace detail
}  // namespace urd
