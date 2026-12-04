// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// What computes with the tags (urd/tags.hpp): each category's table (its answers, which is at least which), a tag as
// its category's table and its answer, the properties of a container or a request as the answers it holds
// (property_set), and what a container's properties must meet for a request (satisfies, promises, demands_of).
// Properties are computed as values, not as types: a request costs the compiler a constant evaluation instead of
// hundreds of class instantiations. Categories are open: any enum with tag types (urd/tags.hpp, tags_of) is one.

#include "urd/property_set_detail.hpp"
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

/// A tag's name, as a request writes it.
constexpr std::string_view tag_name(tag of) { return of.in->names[of.answer]; }

/// The properties stated by Tags, in any order, at most one per category; categories no tag answers keep their root.
template<typename... Tags>
struct properties
{
    static constexpr detail::property_set urd_properties = detail::property_set::of({ Tags::value... });
};
}  // namespace urd
