// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <boost/mp11/set.hpp>

namespace urd
{
/// The kinds whose builders, read through context C, are written, compared and hashed out of line: the writing of
/// those builders and of their views (urd/format.hpp), and the comparison and hash of the handles that hold them
/// (urd/elements/handle.hpp), declared, defined in urd/out_of_line_impl.hpp and instantiated in the sources of C's
/// library (urd/out_of_line_instantiations.hpp: URD_OUT_OF_LINE), so that a source writing or comparing a record calls
/// them for the builders below it instead of compiling them once more; each where the builder is written (compared,
/// hashed) at all. A library specializes it for C beside C's declaration, which every source using those builders sees,
/// with `kinds`, a list of distinct kinds: C's kinds but those whose builders, or views of them, the library writes
/// itself (a record C holds by value inside another stays in place). The source that instantiates them sees what every
/// source using them sees: each kind's builder and view mixin, and the formatters of their fields.
template<typename C>
struct out_of_line
{
};

/// Whether the builders of T read through C are written, compared and hashed out of line: T is one of
/// out_of_line<C>'s kinds.
template<typename T, typename C>
concept OutOfLine = requires { typename out_of_line<C>::kinds; } && boost::mp11::mp_set_contains<typename out_of_line<C>::kinds, T>::value;
}  // namespace urd
