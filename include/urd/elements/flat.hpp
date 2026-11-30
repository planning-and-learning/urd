// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// Records stored flat: the cista containers a record is written with, under urd's names, their hash and equality,
// and how a view resolves them. Include it where flat records are defined; the pools that store them are in
// urd/repr/records/records.hpp and urd/repr/records/arena.hpp, included where such a Store is held.

#include "urd/elements/concepts.hpp"
#include "urd/elements/equal_to.hpp"
#include "urd/elements/flat_containers.hpp"
#include "urd/elements/hash.hpp"
#include "urd/elements/view.hpp"
#include "urd/memory.hpp"

#include <boost/mp11/algorithm.hpp>
#include <cista/containers/optional.h>
#include <cista/containers/pair.h>
#include <cista/containers/string.h>
#include <cista/containers/variant.h>
#include <cista/containers/vector.h>
#include <cstddef>
#include <optional>
#include <ranges>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

namespace urd
{

/// Text hashes as its bytes (Hash<std::string_view>), so equal text hashes alike in every representation; it compares
/// by cista's ==.
template<>
struct Hash<flat_string>
{
    hash_t operator()(const flat_string& text) const noexcept { return Hash<std::string_view> {}(text.view()); }
};

/// Text owns its characters where they do not fit inside it (cista allocates exactly its length).
template<>
struct memory_of<flat_string>
{
    static std::size_t bytes(const flat_string& text) { return text.is_short() ? 0 : text.size(); }
};

/// A flat vector owns the elements it allocated (none where it reads a buffer it was loaded from), and what they own.
template<typename T>
struct memory_of<flat_vector<T>>
{
    static std::size_t bytes(const flat_vector<T>& held)
    { return (held.self_allocated_ ? held.allocated_size_ * sizeof(T) : std::size_t { 0 }) + detail::held_bytes(held); }
};

/// A record that names its members (as flat storage needs) holds what they hold.
template<Serializable T>
struct memory_of<T>
{
    static std::size_t bytes(const T& record)
    {
        return []<auto... Ms>(Members<Ms...> /*members*/, const T& of) { return (std::size_t { 0 } + ... + memory_usage(of.*Ms)); }(T::cista_members(), record);
    }
};

/// A flat vector is a value range: hashed, compared and ordered as its elements.
template<typename T, template<typename> typename Ptr, bool IndexPointers, typename SizeType, class Allocator>
inline constexpr bool value_range<::cista::basic_vector<T, Ptr, IndexPointers, SizeType, Allocator>> = true;

/// A readout written as a member of type M: M's own rule, the inverse of how M is read (resolution<M>::stored). A view
/// of an element gives its index, a range of readouts M's list of them, an optional or a variant of readouts M's
/// optional or variant (each alternative to the one of M's that takes it), a pair its members; a plain value only an M
/// itself, without conversion. A readout M does not take is a compile error naming M.
template<typename M, typename R>
    requires stores<M, R>
[[nodiscard]] M as_member(const R& readout)
{ return resolution<M>::stored(readout); }

/// Whether M is a builder's built form (urd::child, urd::children, urd::optional_child, urd::variant_child): a std
/// container it derives from, named by its alias.
template<typename M>
concept BuiltForm = requires { typename M::variant_type; } || requires { typename M::vector_type; } || requires { typename M::optional_type; };

/// Whether built form M assigns R itself (its operator=).
template<typename M, typename R>
concept AssignsItself = BuiltForm<M> && std::assignable_from<M&, const R&>;

/// Whether the list of built form List appends R itself (its push_back).
template<typename List, typename R>
concept AppendsItself = BuiltForm<List> && requires(List& list, const R& readout) { list.push_back(readout); };

/// Writes a readout into a member: a built form by its own assignment, anything else as the member's type stores it
/// (urd::as_member).
template<typename M, typename R>
    requires(stores<M, R> || AssignsItself<M, R>)
void store(M& member, const R& readout)
{
    if constexpr (AssignsItself<M, R>)
        member = readout;
    else if constexpr (std::same_as<M, R>)
        detail::assign_value(readout, member);  // a value of its own type, written in place (no copy of it)
    else
        member = resolution<M>::stored(readout);
}

/// Appends a readout to a list member: a built form's list by its own push_back, anything else as its element type
/// stores it (urd::as_member).
template<typename List, typename R>
    requires(stores<std::ranges::range_value_t<List>, R> || AppendsItself<List, R>)
void append(List& list, const R& readout)
{
    if constexpr (AppendsItself<List, R>)
        list.push_back(readout);
    else
        list.push_back(resolution<std::ranges::range_value_t<List>>::stored(readout));
}

/// The record data<T> from one readout per field, in field order (fields()), each written as its field's type
/// (urd::store); its index, if it has one, is none.
template<typename T, typename... Readouts>
[[nodiscard]] data<T> make(const Readouts&... readouts)
{
    auto result = data<T>();
    [&]<typename... Fs>(Fields<Fs...> /*fields*/)
    {
        static_assert(sizeof...(Fs) == sizeof...(Readouts), "urd::make: one readout per field of the record, in field order");
        (urd::store(result.*Fs::member, readouts), ...);
    }(data<T>::fields());
    return result;
}

}  // namespace urd
