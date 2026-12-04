// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The machinery behind urd/elements/requirements.hpp. Only urd's own headers include it.

#pragma once

#include "urd/elements/concepts.hpp"
#include "urd/elements/equal_to.hpp"
#include "urd/elements/hash.hpp"
#include "urd/elements/less.hpp"

#include <cassert>
#include <concepts>
#include <cstddef>
#include <functional>
#include <type_traits>
#include <utility>

namespace urd
{
namespace detail
{
/// What order Compare compares elements T by: its projection's result where it projects (urd::by<P>), else T.
template<typename T, typename Compare>
struct order_key_of
{
    using type = T;
};

template<typename T, ProjectingOrder Compare>
struct order_key_of<T, Compare>
{
    using type = std::remove_cvref_t<std::invoke_result_t<decltype(Compare::projection), const T&>>;
};

template<typename T, typename Compare>
using order_key_t = typename order_key_of<T, Compare>::type;

/// Whether the order Compare gives T a key it compares (order_key_t: a projection's result invocable on T, or T).
template<typename T, typename Compare>
concept HasOrderKey = requires { typename order_key_t<T, Compare>; };

/// The single member of a member-identified type, as Members<&K::m> names it.
template<typename List>
struct single_member
{
};

template<auto M>
struct single_member<Members<M>>
{
    static constexpr auto pointer = M;
};

template<typename K>
concept single_member_identified = Identifiable<K> && requires { single_member<decltype(urd::identifying_members_of<K>())>::pointer; };
}  // namespace detail
}  // namespace urd
