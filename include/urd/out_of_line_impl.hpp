// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// The members declared for the builders of the kinds a library keeps out of line (urd::out_of_line:
// urd/elements/out_of_line.hpp): the writing of the builders and of their views (urd/format.hpp: detail::builder_writing,
// detail::view_writing), and the comparison and
// hash of the handles that hold them (urd/elements/handle.hpp: detail::handle_equality, detail::handle_hash). Included only by the sources that instantiate
// them (urd/out_of_line_instantiations.hpp).

#include "urd/elements/equal_to.hpp"
#include "urd/elements/handle.hpp"
#include "urd/elements/hash.hpp"
#include "urd/format.hpp"

#include <stdexcept>

// A builder (a view) with a field fmt has no formatter for cannot be written: writing one raises.
template<typename B>
fmt::format_context::iterator urd::detail::builder_writing<B>::format(const B& value, fmt::format_context& context)
{
    if constexpr (fields_writable<B>())
        return fields_formatter<B> {}.format(value, context);
    else
        throw std::logic_error(fmt::format("urd::format: {} has a field with no formatter", type_spelling<B>::spelled()));
}

template<typename V>
fmt::format_context::iterator urd::detail::view_writing<V>::format(const V& view, fmt::format_context& context)
{
    if constexpr (view_fields_writable<V>())
        return view_formatter<V> {}.format(view, context);
    else
        throw std::logic_error(fmt::format("urd::format: {} has a field with no formatter", type_spelling<V>::spelled()));
}

template<typename B>
bool urd::detail::handle_equality<B, true>::equal(const handle<B>& lhs, const handle<B>& rhs)
{ return EqualTo<B> {}(*lhs, *rhs); }

template<typename B>
urd::hash_t urd::detail::handle_hash<B, true>::hashed(const handle<B>& held)
{ return Hash<B> {}(*held); }
