// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/data.hpp"
#include "urd/elements/handle.hpp"
#include "urd/elements/index.hpp"

#include <boost/mp11/algorithm.hpp>
#include <concepts>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

namespace urd
{

/// The mutable form of a T read through a context C, filled in place before T is stored or read (a state while it is
/// expanded, a denotation while it is computed). It has the members of its record data<T>, under the same names and in
/// the same order: the same record in another memory organization. Where the record holds an index of a child record,
/// the builder holds the child (urd::child: interned, built, or a record not interned yet);
/// the other members as the record holds them, or in a mutable representation of their own. Specialize
/// it per type; views read it as their record, urd::borrowed_view<T, C, builder<T, C>> (or owning_view, shared_view),
/// with the accessors of view_mixin<builder<T, C>, V>.
template<typename T, typename C>
struct builder;

/// A child record T of a builder, in one of three forms: interned (its key K: key<T>, or a key of its own such as a
/// row's; the none key until one is given: a child default-constructs empty), built (a builder of its own), or a record
/// of its own not interned yet; the last two owned by the child through their handles (urd::handle: from a pool, or
/// make_owned). No form carries a context: a child is read through the context of the view that reads its builder,
/// which urd resolves as any variant member (a key as the view its context makes, a handle as its record).
/// C is the context type of the builder that holds it: what a built child's builder is read through.
template<typename T, typename C, typename K = key_t<T>>
using interned_child = K;  ///< A child's interned form: its key.
template<typename T, typename C>
using built_child = handle<builder<T, C>>;  ///< A child's built form.
template<typename T, typename C>
using held_child = handle<data<T>>;  ///< A child's form of a record of its own, not interned yet.

/// A deep copy, and a deep copy into an existing value: a child's copy constructor and copy assignment, defined in
/// urd/elements/clone.hpp (which urd/elements/children.hpp includes), where a child is copied.
template<typename V>
V clone(const V& value);
template<typename V>
void clone_into(const V& from, V& into);

/// A child of a builder in one of its three forms, a std::variant of them (std::get, std::visit read it), assigned by
/// what it is given (no conversion otherwise): a key its interned form; the view of an interned record of T, or what a
/// repository's insert returns (the pair of that view or key and whether it was created), its key; a built or held
/// child (a handle, moved in) that form.
template<typename T, typename C, typename K = key_t<T>>
class child : public std::variant<interned_child<T, C, K>, built_child<T, C>, held_child<T, C>>
{
public:
    using variant_type = std::variant<interned_child<T, C, K>, built_child<T, C>, held_child<T, C>>;

    using variant_type::variant_type;

    child() = default;

    /// A copy: a built or held child copied into a slot of its own of the same pool (urd::clone), an interned one as it is.
    child(const child& other) : variant_type(static_cast<variant_type&&>(urd::clone(other))) {}

    /// A copy into this child: into the record it holds where it holds one of the same form, its buffers kept
    /// (urd::clone_into), a copy of its own otherwise.
    child& operator=(const child& other)
    {
        urd::clone_into(other, *this);
        return *this;
    }

    child(child&&) noexcept = default;
    child& operator=(child&&) noexcept = default;
    ~child() = default;

    /// One of its forms as a std::variant holds it (what a resolution stores).
    child& operator=(variant_type&& other)
    {
        variant_type::operator=(std::move(other));
        return *this;
    }

    child& operator=(K key)
    {
        this->template emplace<0>(key);
        return *this;
    }

    template<typename V>
    child& operator=(const index_view<T, V, K>& view)
    { return *this = view.index(); }

    template<typename I>
    child& operator=(const std::pair<I, bool>& inserted)
    { return *this = inserted.first; }

    child& operator=(built_child<T, C>&& built)
    {
        this->template emplace<1>(std::move(built));
        return *this;
    }

    child& operator=(held_child<T, C>&& held)
    {
        this->template emplace<2>(std::move(held));
        return *this;
    }
};

namespace detail
{
template<typename B>
inline constexpr bool child_type = false;
template<typename U, typename C, typename K>
inline constexpr bool child_type<child<U, C, K>> = true;
}  // namespace detail

/// Whether B is a child (urd::child): a record's key as a builder holds it, in one of its three forms.
template<typename B>
concept Child = detail::child_type<B>;

/// The builder a child holds, to fill: where it holds none (it is interned or a record), the one `make` gives (a
/// function of no argument that returns a built_child: the heap's make_owned, any other maker).
template<typename T, typename C, typename K, std::invocable Make>
builder<T, C>& builder_of(child<T, C, K>& held, Make make)
{
    if (!std::holds_alternative<built_child<T, C>>(held))
        held.template emplace<built_child<T, C>>(make());
    return *std::get<built_child<T, C>>(held);
}

/// Whether Pool hands out handles of its slots (a Store of slots: make_handle()).
template<typename Pool>
concept HandsOutHandles = requires(Pool& pool) { pool.make_handle(); };

/// The builder a child holds, to fill: a new one from `pool` (a Store of slots of builder<T, C>) where it holds none.
template<typename T, typename C, typename K, HandsOutHandles Pool>
builder<T, C>& builder_of(child<T, C, K>& held, Pool& pool)
{
    return urd::builder_of(held, [&pool]() -> built_child<T, C> { return pool.make_handle(); });
}

/// Whether Storage checks out builders of T read through C: a storage of pools of many kinds, which hands out a builder
/// of the kind it is asked for (storage.template checkout<T>()).
template<typename Storage, typename T, typename C>
concept ChecksOutBuilders = requires(Storage& storage) {
    { storage.template checkout<T>() } -> std::same_as<built_child<T, C>>;
};

/// The builder a child holds, to fill: one `storage` checks out of the child's kind where it holds none.
template<typename T, typename C, typename K, ChecksOutBuilders<T, C> Storage>
builder<T, C>& builder_of(child<T, C, K>& held, Storage& storage)
{
    return urd::builder_of(held, [&storage]() -> built_child<T, C> { return storage.template checkout<T>(); });
}

/// The builder a child holds built, to write in place: std::bad_variant_access where it holds its key or a record (its
/// context unpacks it first: urd::unpacked).
template<typename T, typename C, typename K>
builder<T, C>& built(child<T, C, K>& held)
{ return *std::get<built_child<T, C>>(held); }

template<typename T, typename C, typename K>
const builder<T, C>& built(const child<T, C, K>& held)
{ return *std::get<built_child<T, C>>(held); }

/// The contents of a builder, taken out of it: `built` is left as a new one (each child the none key), fit to be filled
/// again. What keeps a builder that its owner reuses (a pooled one, a generator's): moving it out would leave its built
/// children's handles null.
template<Builder B>
[[nodiscard]] B take(B& built)
{
    auto taken = B();
    std::swap(taken, built);
    return taken;
}

}  // namespace urd

/// A child reads as the variant of its forms (std::variant_size, std::variant_alternative).
template<typename T, typename C, typename K>
struct std::variant_size<urd::child<T, C, K>> : std::variant_size<typename urd::child<T, C, K>::variant_type>
{
};

template<std::size_t I, typename T, typename C, typename K>
struct std::variant_alternative<I, urd::child<T, C, K>> : std::variant_alternative<I, typename urd::child<T, C, K>::variant_type>
{
};
