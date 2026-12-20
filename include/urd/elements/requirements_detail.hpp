// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The machinery behind urd/elements/requirements.hpp. Only urd's own headers include it.

#pragma once

#include "urd/elements/concepts.hpp"
#include "urd/elements/equal_to.hpp"
#include "urd/elements/hash.hpp"
#include "urd/elements/less.hpp"

#include <boost/mp11/utility.hpp>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <functional>
#include <tuple>
#include <type_traits>
#include <utility>

namespace urd::detail
{
/// What order Compare compares elements T by: its projection's result where it projects (urd::by<P>), else T.
template<typename T, typename Compare>
using projected_t = typename Compare::template key<T>;

template<typename T, typename Compare>
using order_key_t = boost::mp11::mp_eval_if_c<!ProjectingOrder<Compare>, T, projected_t, T, Compare>;

/// Whether K is an index wrapper: identified by one integral member (`struct Id { std::uint32_t value; }`), which
/// index_of reads.
template<typename K>
concept IndexWrapper = Identifiable<K> && std::tuple_size_v<identity_t<K>> == 1 && std::integral<std::remove_cvref_t<std::tuple_element_t<0, identity_t<K>>>>;
}  // namespace urd::detail
