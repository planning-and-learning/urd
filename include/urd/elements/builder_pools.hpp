// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/builder_pools_detail.hpp"
#include "urd/elements/child.hpp"
#include "urd/elements/children.hpp"
#include "urd/elements/handle.hpp"

#include <boost/mp11.hpp>

namespace urd
{

/// One pool of reusable builders per kind of the list Types (a boost::mp11 list, each kind before the kinds of its parts:
/// the pools are destroyed in list order, so a builder back in its pool, which holds its parts, goes before them), read
/// through context C, each behind a pointer: a writer checks out a builder of T (checkout<T>()), fills it, and gives it back by dropping its handle (its
/// slot returns to the pool, its buffers kept). A kind needs only its builder to be pooled, no record. Each builder is
/// read through the context its records are (child_context of its key: C, or the repository C nests that holds T). It checks out
/// builders as urd names it (ChecksOutBuilders), so a child is filled with one of its kind by builder_of(child, pools).
/// builder_pools_impl.hpp defines the pools and the members; a library instantiates its pools in one source
/// (builder_pools_instantiations.hpp), so that its other sources complete no pool.
template<typename C, typename Types>
class BuilderPools;

/// A builder of T as pools of context C pool it: read through the context its records are (child_context of its key).
template<typename T, typename C>
using pooled_builder = builder<T, child_context_t<key_t<T>, C>>;

template<typename C, typename... Ts>
class BuilderPools<C, boost::mp11::mp_list<Ts...>> : private detail::builder_pool_at<Ts, C>...
{
public:
    /// The context the builders' children are read through.
    using Context = C;
    using Types = boost::mp11::mp_list<Ts...>;
    static_assert(boost::mp11::mp_is_set<Types>::value, "urd::BuilderPools: each type once");
    /// The pools whose members a library instantiates (builder_pools_instantiations.hpp): these.
    using Base = BuilderPools;

    BuilderPools();
    BuilderPools(const BuilderPools&) = delete;
    BuilderPools& operator=(const BuilderPools&) = delete;
    BuilderPools(BuilderPools&&) = delete;
    BuilderPools& operator=(BuilderPools&&) = delete;
    ~BuilderPools();

    /// A pooled builder of T, emptied field by field (clear_fields), its own key none where it has one (a builder reused
    /// is a new one), its buffers kept: what a writer fills.
    template<typename T>
        requires(boost::mp11::mp_set_contains<Types, T>::value)
    [[nodiscard]] handle<pooled_builder<T, C>> checkout()
    { return do_checkout<T>(); }

private:
    // What a library instantiates: the constrained member above, unconstrained, which it forwards to. Clang names an
    // instantiation's requires-clause in its symbol and g++ does not, so only unconstrained symbols link between code
    // built by either.
    template<typename T>
    [[nodiscard]] handle<pooled_builder<T, C>> do_checkout();
};

}  // namespace urd
