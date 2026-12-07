// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/concepts.hpp"
#include "urd/property_set.hpp"
#include "urd/store_decl.hpp"

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <ranges>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

namespace urd
{
/// What a container guarantees (urd/traits.hpp).
template<typename R>
struct container_traits;

namespace detail
{

template<typename X>
struct traits_of
{
    using type = container_traits<std::remove_cvref_t<X>>;
};

/// Whether X states its own properties (urd_properties): a representation urd chooses from.
template<typename X>
concept DeclaresProperties = requires { X::urd_properties; };

template<typename X>
    requires(!is_store<X>) && DeclaresProperties<X>
struct traits_of<X>
{
    using type = X;
};

}  // namespace detail
}  // namespace urd
