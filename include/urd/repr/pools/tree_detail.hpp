// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/concepts.hpp"
#include "urd/elements/data.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/repr/pools/pools.hpp"
#include "urd/repr/pools/pools_fwd.hpp"
#include "urd/repr/values/indexed.hpp"
#include "urd/traits.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace urd::detail
{

/// The children per node of the trees a request asks for (urd::tree_arity<N>), else 4.
template<typename S>
inline constexpr std::size_t arity_of = S::urd_properties.template get<branching>() == branching::none ?
                                            4 :
                                            std::size_t { 1 } << static_cast<unsigned>(S::urd_properties.template get<branching>());

template<bool ThreadSafe, typename S>
struct representation_of<tree_pool_decl<false, ThreadSafe>, S>
{
    static_assert(std::same_as<typename S::handle_type, urd::index<typename S::element_type>>,
                  "urd::Store: a tree pool hands out its own handles (a root and a size), not the index urd::pool<V, H> names");
    using type = repr::TreeVectorSet<typename S::element_type, arity_of<S>, ThreadSafe>;
};

template<bool ThreadSafe, typename S>
struct representation_of<zero_subtrees_pool_decl<ThreadSafe>, S>
{
    static_assert(std::same_as<typename S::handle_type, urd::index<typename S::element_type>>,
                  "urd::Store: a tree pool hands out its own handles (a root and a size), not the index urd::pool<V, H> names");
    using type = repr::TreeVectorSet<typename S::element_type, arity_of<S>, ThreadSafe, true>;
};

template<bool ThreadSafe, typename S>
struct representation_of<tree_pool_decl<true, ThreadSafe>, S>
{
    static_assert(std::same_as<typename S::handle_type, urd::index<typename S::element_type>>,
                  "urd::Store: a tree pool hands out its own handles (a root and a size), not the index urd::pool<V, H> names");
    using type = repr::TreeBitsetSet<typename S::element_type, arity_of<S>, ThreadSafe>;
};

}  // namespace urd::detail
