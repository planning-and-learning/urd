// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once
// A record held by its handle: a slot of a Store of slots (Store::make_handle), given back when the handle goes. The
// handle names no Store, so that a record may hold handles of its own kind and a library may keep its pools out of its
// headers.
#include "urd/elements/equal_to.hpp"
#include "urd/elements/handle_decl.hpp"
#include "urd/elements/handle_detail.hpp"
#include "urd/elements/hash.hpp"
#include "urd/elements/out_of_line.hpp"

#include <cstdint>
#include <memory>
#include <utility>

namespace urd
{

/// What gives a record back to the Store of slots it came from when its handle goes: the Store, the record's slot
/// there, and the Store's function that gives it back (its releaser: urd::slot_release, then erase); and the Store's
/// function that draws another slot of it (its record as the slot kept it), so that a handle is cloned into the same
/// Store (urd::clone), where it has one (a Store of keyed slots has none: a slot is drawn under a key).
struct release
{
    void* store = nullptr;
    std::uint64_t slot = 0;
    void (*give_back)(void* store, std::uint64_t slot, void* record) noexcept = nullptr;
    void* (*acquire)(void* store, std::uint64_t& slot) = nullptr;

    void operator()(void* record) const noexcept { give_back(store, slot, record); }
};

/// A record held by its handle on the heap, owned by no Store: deleted when its handle goes, and cloned onto the heap
/// (urd::clone). What a child holds where no pool is at hand (a builder made in Python, a test).
template<typename R, typename... Args>
handle<R> make_owned(Args&&... args)
{
    auto release = urd::release {};
    release.give_back = [](void* /*store*/, std::uint64_t /*slot*/, void* record) noexcept { std::default_delete<R> {}(static_cast<R*>(record)); };
    release.acquire = [](void* /*store*/, std::uint64_t& /*slot*/) -> void* { return std::make_unique<R>().release(); };
    return handle<R>(std::make_unique<R>(std::forward<Args>(args)...).release(), release);
}

/// Whether a handle's record is on the heap (make_owned), not in a slot of a Store.
template<typename R>
[[nodiscard]] bool is_owned(const handle<R>& held) noexcept
{ return held.get_deleter().store == nullptr; }

/// A copy of the record a handle holds, in a slot of its own of the same Store (urd/elements/clone.hpp).
template<typename R>
handle<R> clone(const handle<R>& held);

/// A record held by its handle equals another as the records they hold (a handle a record or a builder holds is never null).
template<typename R>
struct EqualTo<handle<R>>
{
    // Unconstrained: a record may hold handles of its own kind (a call stack's caller), whose constraint would recurse.
    bool operator()(const handle<R>& lhs, const handle<R>& rhs) const { return EqualTo<R> {}(*lhs, *rhs); }
};

/// A record held by its handle hashes as the record it holds.
template<typename R>
struct Hash<handle<R>>
{
    hash_t operator()(const handle<R>& held) const { return Hash<R> {}(*held); }
};

namespace detail
{
/// How a handle of builder B kept out of line (urd::out_of_line) is compared and hashed: by members declared here, defined
/// in urd/out_of_line_impl.hpp and instantiated with B's kinds (urd/out_of_line_instantiations.hpp), where B is compared
/// (hashed) at all. Whether it is, is read when a handle of it is compared, not in the handle's own constraint: a record
/// may hold handles of its own kind, whose comparability would then depend on itself.
template<typename B, bool = EqualityComparableByEqualTo<B>>
struct handle_equality
{
};

template<typename B>
struct handle_equality<B, true>
{
    static bool equal(const handle<B>& lhs, const handle<B>& rhs);
};

template<typename B, bool = Hashable<B>>
struct handle_hash
{
};

template<typename B>
struct handle_hash<B, true>
{
    static hash_t hashed(const handle<B>& held);
};
}  // namespace detail

/// A builder of a kind its context's library compares out of line (urd::out_of_line<C>), held by its handle: compared
/// and hashed as above, by the members of detail::handle_equality and detail::handle_hash, which only the sources that
/// instantiate them define (urd/out_of_line_instantiations.hpp).
template<typename T, typename C>
    requires OutOfLine<T, C>
struct EqualTo<handle<builder<T, C>>>
{
    // Unconstrained, as above.
    bool operator()(const handle<builder<T, C>>& lhs, const handle<builder<T, C>>& rhs) const
    { return detail::handle_equality<builder<T, C>>::equal(lhs, rhs); }
};

template<typename T, typename C>
    requires OutOfLine<T, C>
struct Hash<handle<builder<T, C>>>
{
    hash_t operator()(const handle<builder<T, C>>& held) const { return detail::handle_hash<builder<T, C>>::hashed(held); }
};

template<HasFields T>
void clear_fields(T& built);

/// Empties a member, keeping the buffers it owns: by its clear(); a record or a builder held in place field by field;
/// anything else set to its default (a child to the none key, giving back what it held).
template<typename M>
void empty_member(M& member)
{
    if constexpr (Clearable<M>)
        member.clear();
    else if constexpr (HasFields<M>)
        urd::clear_fields(member);
    else
        member = M {};
}

/// @brief Empties every field a record or a builder declares (HasFields), keeping the buffers they own
/// (urd::empty_member). One reused in place (a checked-out builder, a scratch record) is reset with it; its own
/// index, no field, stays (interning writes it).
template<HasFields T>
void clear_fields(T& built)
{
    [&]<typename... Fs>(Fields<Fs...> /*fields*/) { (urd::empty_member(built.*Fs::member), ...); }(typename T::fields {});
}

}  // namespace urd
