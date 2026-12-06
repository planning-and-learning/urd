// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/store/store_facts.hpp"
#include "urd/config.hpp"
#include "urd/elements/equal_to.hpp"
#include "urd/elements/handle.hpp"
#include "urd/elements/hash.hpp"
#include "urd/elements/index.hpp"
#include "urd/elements/less.hpp"
#include "urd/memory.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/registry/select.hpp"
#include "urd/spec.hpp"
#include "urd/store/appending.hpp"
#include "urd/store/assigning.hpp"
#include "urd/store/capacity.hpp"
#include "urd/store/contiguous_data.hpp"
#include "urd/store/ends.hpp"
#include "urd/store/entries.hpp"
#include "urd/store/equality.hpp"
#include "urd/store/graph.hpp"
#include "urd/store/grouping.hpp"
#include "urd/store/indexes.hpp"
#include "urd/store/insertion.hpp"
#include "urd/store/inverse.hpp"
#include "urd/store/iteration.hpp"
#include "urd/store/layers.hpp"
#include "urd/store/lookup.hpp"
#include "urd/store/multi_values.hpp"
#include "urd/store/ordered_lookup.hpp"
#include "urd/store/ordering.hpp"
#include "urd/store/pool.hpp"
#include "urd/store/positions.hpp"
#include "urd/store/queue_access.hpp"
#include "urd/store/records.hpp"
#include "urd/store/removal.hpp"
#include "urd/store/scopes.hpp"
#include "urd/store/set_algebra.hpp"
#include "urd/store/shape.hpp"
#include "urd/store/sizing.hpp"
#include "urd/store/slots.hpp"
#include "urd/store/types.hpp"
#include "urd/store/values_by_key.hpp"
#include "urd/traits.hpp"
#include <algorithm>
#include <cassert>
#include <compare>
#include <concepts>
#include <cstddef>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <ranges>
#include <type_traits>
#include <utility>
#include <vector>

namespace urd
{
namespace detail
{

/// The first base of a Store: its container's headers are included here. Where they are not, the request resolved
/// to a missing_container (urd/registry/select.hpp), whose arguments name the request, the container and the headers
/// to include; the error is this one, at the first Store instantiated.
template<typename R>
struct complete_representation
{
};

/// Whether a representation R is serialized whole, with the record that holds its Store (cista's containers): said
/// beside its declaration (urd/repr/sequences/flat_sequence_detail.hpp).
template<typename R>
inline constexpr bool serialized_whole = false;

template<typename S, fixed_string Container, typename Missing>
struct complete_representation<missing_container<S, Container, Missing>>
{
    static_assert(false,
                  "urd::Store: this file does not include the headers that define the container its request resolves to. "
                  "#include each header urd::include<\"...\"> names in the mp_list above, in that order "
                  "(docs/RESOLUTION.md names each request's)");
};

/// What a Store<Kind, Tags...> is over: its spec, the request without over<R>, and its representation, R where an
/// over<R> is among the Tags (which must serve the spec), else the container urd chooses for the spec.
template<typename S, typename Forced>
struct representation_over
{
    static_assert(
        []
        {
            for (std::size_t each = 0; each < serving_v<S>.count; ++each)
                if (table_of<typename S::kind>[serving_v<S>.held[each]].id == declaration_of<Forced>::declaration::id)
                    return true;
            return false;
        }(),
        "urd::Store: over<R>: R does not serve the request");
    using type = Forced;
};

template<typename S>
struct representation_over<S, void>
{
    using type = container_for<S>;
};

template<typename Kind, typename... Tags>
struct store_parts
{
    using spec = typename to_spec<Kind, Tags...>::type;
    using representation = typename representation_over<spec, typename over_in<Tags...>::type>::type;
};

}  // namespace detail
}  // namespace urd
