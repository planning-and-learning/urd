// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// A record's content read through its views: hashed and compared by the values its identifying members read as, each
// read through the view (a child as the view of the record it names, read so in turn), not by the view's identity. So
// the forms of one kind (a builder, a record held in place, an interned record) with the same content hash and compare
// alike, read through any contexts.

#include "urd/elements/content_detail.hpp"
#include "urd/elements/child.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/equal_to.hpp"
#include "urd/elements/hash.hpp"
#include "urd/elements/view_decl.hpp"

#include <boost/container_hash/hash.hpp>
#include <cstddef>
#include <ranges>
#include <type_traits>
#include <variant>

namespace urd
{

/// The hash of what a view reads: its record form's identifying members, each read through the view (a child as the
/// content of the record it names), combined as urd::Hash combines them. A builder's view hashes as Hash hashes the
/// builder where each identifying member hashes so too (a value; a builder held in place, read as its view), not where
/// one is a child (Hash takes a child by its form); the record a builder interns to, held in place or interned, hashes
/// as the builder's view does, read through any context.
template<View V>
hash_t hash_content(const V& view)
{ return detail::hash_read_members(view, urd::identifying_members_of<record_of<V>>()); }

/// Whether two views of one kind read equal content (hash_content's): their record forms' identifying members, by
/// position, read through each view.
template<View V, View W>
    requires std::same_as<view_kind_t<V>, view_kind_t<W>>
bool equal_content(const V& lhs, const W& rhs)
{ return detail::equal_read_members(lhs, rhs, urd::identifying_members_of<record_of<V>>(), urd::identifying_members_of<record_of<W>>()); }

}  // namespace urd
