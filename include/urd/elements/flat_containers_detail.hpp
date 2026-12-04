// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The machinery behind urd/elements/flat_containers.hpp. Only urd's own headers include it.

#pragma once

#include "urd/elements/index.hpp"

#include <boost/mp11/algorithm.hpp>
#include <cista/containers/optional.h>
#include <cista/containers/pair.h>
#include <cista/containers/string.h>
#include <cista/containers/variant.h>
#include <cista/containers/vector.h>

namespace urd
{
namespace detail
{
template<typename T>
inline constexpr bool flat_vector_type = false;
template<typename T>
inline constexpr bool flat_vector_type<::cista::offset::vector<T>> = true;
template<typename T>
inline constexpr bool flat_variant_type = false;
template<typename... Ts>
inline constexpr bool flat_variant_type<::cista::offset::variant<Ts...>> = true;
template<typename T>
inline constexpr bool flat_optional_type = false;
template<typename T>
inline constexpr bool flat_optional_type<::cista::optional<T>> = true;
template<typename T>
inline constexpr bool flat_pair_type = false;
template<typename T1, typename T2>
inline constexpr bool flat_pair_type<::cista::pair<T1, T2>> = true;
}  // namespace detail
}  // namespace urd
