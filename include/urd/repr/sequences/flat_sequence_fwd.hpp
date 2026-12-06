// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// A sequence packed flat (cista's offset vector, what a stored record holds its lists as), declared with what the
// registry reads of it. Defined in urd/repr/sequences/flat_sequence.hpp.

#include "urd/cost.hpp"
#include "urd/registry/declaration.hpp"
#include "urd/registry/derived.hpp"
#include "urd/traits.hpp"
#include "urd/type_traits_of.hpp"

namespace urd::detail
{

struct flat_vector_decl
{
    static constexpr std::string_view id = "flat_vector";
    static constexpr auto headers = header_list<1> { "urd/repr/sequences/flat_sequence.hpp" };
    using kind = sequence_kind;
    static constexpr property_set provides = property_set::of(
        { position::positional, layout::contiguous, packing::flat, memory::retains, clearing::proportional_clear, room::reservable });
    static constexpr property_set relies_on = relies(stated({ packing::flat }));  // only where a request packs it flat
    static constexpr std::array<tag, 1> gives_elements { memory::reclaims };
    using operation_costs = cost_table<cost_entry<operation::insert, costs::one_a>,
                                       cost_entry<operation::erase, costs::lin_n>,
                                       cost_entry<operation::clear, costs::lin_n>,
                                       cost_entry<operation::iterate, costs::lin_n>,
                                       cost_entry<operation::access, costs::one>>;
    static constexpr double words = 2.0;
    static constexpr std::string_view description = "cista offset vector (serialized as a whole)";
    static constexpr std::string_view holds = "one array, its pointer an offset; serialized with its record";
};

}  // namespace urd::detail
