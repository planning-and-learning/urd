// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/concepts.hpp"
#include "urd/elements/index.hpp"
#include "urd/memory.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/wrappers/layered_fwd.hpp"
#include "urd/traits.hpp"
#include <algorithm>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace urd::repr
{
namespace detail
{
/// Whether a pool V was built with a bit width an Arg gives (width()).
template<typename V, typename Arg>
concept BuiltWithWidth = requires(const V& value, const Arg& arg) {
    { value.width() == arg } -> std::convertible_to<bool>;
};

/// Whether a pool V was built with the column widths an Arg gives (column_widths()).
template<typename V, typename Arg>
concept BuiltWithColumnWidths = requires(const V& value, const Arg& arg) {
    { value.column_widths() == arg } -> std::convertible_to<bool>;
};
}  // namespace detail
}  // namespace urd::repr

namespace urd::detail
{

/// Over its part's container for the request.
template<typename Part, typename S>
struct representation_of<layered_decl<Part, false>, S>
{
    using type = repr::Layered<typename representation_of<Part, S>::type>;
};

}  // namespace urd::detail
