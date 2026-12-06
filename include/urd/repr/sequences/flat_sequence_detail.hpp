// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/flat_containers.hpp"
#include "urd/repr/sequences/flat_sequence_fwd.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/store_detail.hpp"
#include "urd/traits.hpp"

namespace urd::detail
{

template<typename T>
struct declaration_of<::cista::offset::vector<T>>
{
    using declaration = flat_vector_decl;
    static constexpr property_set roles = roles_of<urd::sequence<T>>();
};

/// cista's vector is serialized with the record that holds it (a Store over it names it its cista member).
template<typename T>
inline constexpr bool serialized_whole<::cista::offset::vector<T>> = true;

template<typename S>
struct representation_of<flat_vector_decl, S>
{
    using type = ::cista::offset::vector<typename S::element_type>;
};

}  // namespace urd::detail
