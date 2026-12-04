// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The indentation urd's formatters write at (urd/format.hpp): a new line at the current depth, one level deeper while
// a scoped_indent lives.

#pragma once

#include "urd/indent_detail.hpp"

#include <cstddef>
#include <string>

namespace urd
{
/// A new line at the current indentation (scoped_indent): what a formatter writes to begin a line of its own.
inline std::string new_line() { return "\n" + std::string(static_cast<std::size_t>(4 * detail::indent_level()), ' '); }

/// Indentation one level deeper while it lives: what urd writes inside it (a record's fields, a list's elements) is
/// indented by 4 more spaces, on this thread.
class scoped_indent
{
public:
    scoped_indent() noexcept { ++detail::indent_level(); }

    scoped_indent(const scoped_indent&) = delete;
    scoped_indent& operator=(const scoped_indent&) = delete;
    scoped_indent(scoped_indent&&) = delete;
    scoped_indent& operator=(scoped_indent&&) = delete;

    ~scoped_indent() { --detail::indent_level(); }
};
}  // namespace urd
