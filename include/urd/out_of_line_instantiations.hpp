// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// Explicit instantiations of what a library keeps out of line for the builders of the kinds of context C
// (urd::out_of_line<C>::kinds: urd/elements/out_of_line.hpp) in the source that defines it: the formatters of the
// builders and their views, and the EqualTo and Hash of the handles that hold them,
//
//     URD_OUT_OF_LINE(C, Count)
//
// where Count is the number of the kinds (checked against the list), or URD_OUT_OF_LINE_KINDS(C, First, Last) in each
// source a library splits them over (brokkr's template rule T5). That source sees every formatter, EqualTo and Hash
// the library specializes for the builders' fields, as the library's other sources do. It sees the definitions of the
// writers of every context too, so one that writes a builder of another context (C2) declares C2's instantiated
// elsewhere, with URD_OUT_OF_LINE_EXTERN(C2, Count) (brokkr's template rule T3), instead of instantiating them once more.

#include "urd/out_of_line_impl.hpp"

#include <boost/mp11.hpp>
#include <boost/preprocessor/repetition/repeat_from_to.hpp>

namespace urd::detail
{
/// Whether T is defined where this is asked first: what is kept out of line for a kind asks whether its builder is
/// written, compared and hashed, which an undefined builder would answer wrongly, and for good.
template<typename T>
concept complete = requires { sizeof(T); };
}  // namespace urd::detail

// NOLINTBEGIN(cppcoreguidelines-macro-usage,bugprone-macro-parentheses): explicit instantiations are declarations a
// function cannot write; C (a type) is spliced in where parentheses cannot go.
/// The I-th kind kept out of line through C, and its builder.
#define URD_OUT_OF_LINE_KIND(I, C) ::boost::mp11::mp_at_c<::urd::out_of_line<C>::kinds, I>
#define URD_OUT_OF_LINE_BUILDER(I, C) ::urd::builder<URD_OUT_OF_LINE_KIND(I, C), C>
/// What is kept out of line for the I-th kind of C.
#define URD_OUT_OF_LINE_AT(z, I, C)                                                                                                  \
    static_assert(::urd::detail::complete<URD_OUT_OF_LINE_BUILDER(I, C)>, "URD_OUT_OF_LINE: a builder not defined here");            \
    template struct ::urd::detail::builder_writing<URD_OUT_OF_LINE_BUILDER(I, C)>;                                                   \
    template struct ::urd::detail::view_writing<::urd::borrowed_view<URD_OUT_OF_LINE_KIND(I, C), C, URD_OUT_OF_LINE_BUILDER(I, C)>>; \
    template struct ::urd::detail::handle_equality<URD_OUT_OF_LINE_BUILDER(I, C)>;                                                   \
    template struct ::urd::detail::handle_hash<URD_OUT_OF_LINE_BUILDER(I, C)>;
/// That what is kept out of line for the I-th kind of C is instantiated elsewhere.
#define URD_OUT_OF_LINE_EXTERN_AT(z, I, C)                                                                                                  \
    static_assert(::urd::detail::complete<URD_OUT_OF_LINE_BUILDER(I, C)>, "URD_OUT_OF_LINE_EXTERN: a builder not defined here");            \
    extern template struct ::urd::detail::builder_writing<URD_OUT_OF_LINE_BUILDER(I, C)>;                                                   \
    extern template struct ::urd::detail::view_writing<::urd::borrowed_view<URD_OUT_OF_LINE_KIND(I, C), C, URD_OUT_OF_LINE_BUILDER(I, C)>>; \
    extern template struct ::urd::detail::handle_equality<URD_OUT_OF_LINE_BUILDER(I, C)>;                                                   \
    extern template struct ::urd::detail::handle_hash<URD_OUT_OF_LINE_BUILDER(I, C)>;
/// What is kept out of line for the kinds First to Last.
#define URD_OUT_OF_LINE_KINDS(C, First, Last) BOOST_PP_REPEAT_FROM_TO(First, Last, URD_OUT_OF_LINE_AT, C)
/// What is kept out of line for every one of its Count kinds.
#define URD_OUT_OF_LINE(C, Count)                                                                                    \
    static_assert(::boost::mp11::mp_size<::urd::out_of_line<C>::kinds>::value == (Count), "URD_OUT_OF_LINE: Count"); \
    URD_OUT_OF_LINE_KINDS(C, 0, Count)
/// That what is kept out of line for every one of C's Count kinds is instantiated elsewhere.
#define URD_OUT_OF_LINE_EXTERN(C, Count)                                                                                    \
    static_assert(::boost::mp11::mp_size<::urd::out_of_line<C>::kinds>::value == (Count), "URD_OUT_OF_LINE_EXTERN: Count"); \
    BOOST_PP_REPEAT_FROM_TO(0, Count, URD_OUT_OF_LINE_EXTERN_AT, C)
// NOLINTEND(cppcoreguidelines-macro-usage,bugprone-macro-parentheses)
