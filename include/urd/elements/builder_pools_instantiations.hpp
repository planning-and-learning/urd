// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// Explicit instantiations of a library's builder pools (builder_pools.hpp), in the one source that defines them
// (PREFIX empty) and declared in the others (PREFIX extern):
//
//     URD_BUILDER_POOLS(, Pools, Count)
//
// where Pools is a BuilderPools and Count the number of its kinds (checked against its list).

#include "urd/elements/builder_pools_detail.hpp"
#include "urd/elements/builder_pools_impl.hpp"

#include <boost/mp11.hpp>
#include <boost/preprocessor/repetition/repeat.hpp>
#include <boost/preprocessor/repetition/repeat_from_to.hpp>
#include <boost/preprocessor/tuple/elem.hpp>
#include <cstddef>

// NOLINTBEGIN(cppcoreguidelines-macro-usage,bugprone-macro-parentheses): explicit instantiations are declarations a
// function cannot write; PREFIX (extern or nothing) and Pools (a type) are spliced in where parentheses cannot go.

/// The checkout of the I-th kind of Pools (ARGS: (PREFIX, Pools)).
#define URD_BUILDER_POOLS_AT(z, I, ARGS)                                                                                                          \
    BOOST_PP_TUPLE_ELEM(2, 0, ARGS)                                                                                                               \
    template ::urd::handle<                                                                                                                       \
        ::urd::pooled_builder<::urd::detail::pooled_type<BOOST_PP_TUPLE_ELEM(2, 1, ARGS), I>, typename BOOST_PP_TUPLE_ELEM(2, 1, ARGS)::Context>> \
        BOOST_PP_TUPLE_ELEM(2, 1, ARGS)::Base::do_checkout<::urd::detail::pooled_type<BOOST_PP_TUPLE_ELEM(2, 1, ARGS), I>>();

/// The constructor and destructor of Pools.
#define URD_BUILDER_POOLS_MEMBERS(PREFIX, Pools) \
    PREFIX template Pools::Base::BuilderPools(); \
    PREFIX template Pools::Base::~Base();

/// Every member of Pools, of its Count kinds.
#define URD_BUILDER_POOLS(PREFIX, Pools, Count)                                                                 \
    static_assert(::boost::mp11::mp_size<typename Pools::Types>::value == (Count), "URD_BUILDER_POOLS: Count"); \
    URD_BUILDER_POOLS_MEMBERS(PREFIX, Pools)                                                                    \
    BOOST_PP_REPEAT(Count, URD_BUILDER_POOLS_AT, (PREFIX, Pools))

/// The checkouts of the kinds First to Last of Pools (a library splitting its instantiations over several sources).
#define URD_BUILDER_POOLS_TYPES(PREFIX, Pools, First, Last) BOOST_PP_REPEAT_FROM_TO(First, Last, URD_BUILDER_POOLS_AT, (PREFIX, Pools))

// NOLINTEND(cppcoreguidelines-macro-usage,bugprone-macro-parentheses)
