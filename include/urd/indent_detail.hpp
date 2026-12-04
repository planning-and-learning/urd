// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

namespace urd::detail
{
/// The indentation of what is written on this thread: 4 spaces per scoped_indent open around it.
inline int& indent_level() noexcept
{
    thread_local int level = 0;
    return level;
}
}  // namespace urd::detail
