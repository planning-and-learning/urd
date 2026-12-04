// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// How a record says that a member's elements are children by their position (urd/elements/children.hpp).

#pragma once

namespace urd
{
/// How the elements of a record's member Member are read where each is a child or a plain value by its position, as the
/// record and its context say (a row's values: by its relation's column types). Specialized beside the record, with
/// `child_type` (the key a child element holds), `is_child(stored, context, position)` (stored: the record in any of its
/// stored forms, urd::stored_field), `child(element)` (the key an element holds) and `element(child_type)` (an element
/// holding a key). urd's builders read such a member element by element (build_from: a child as the view it names).
template<auto Member>
struct element_children
{
};

/// Whether the elements of member Member are children or plain values by their position (element_children).
template<auto Member>
concept HasElementChildren = requires { typename element_children<Member>::child_type; };
}  // namespace urd
