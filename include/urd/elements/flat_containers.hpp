// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef URD_ELEMENTS_FLAT_CONTAINERS_HPP_
#define URD_ELEMENTS_FLAT_CONTAINERS_HPP_

// The cista containers a record is written with, under urd's names, the concepts naming them, and their hash, memory
// and range traits. The pools that store flat records are in urd/repr/records/records.hpp and
// urd/repr/records/arena.hpp, included where such a Store is held.

#include "urd/elements/flat_containers_detail.hpp"
#include "urd/elements/hash.hpp"
#include "urd/elements/index.hpp"
#include "urd/memory.hpp"

#include <boost/mp11/algorithm.hpp>
#include <cista/containers/optional.h>
#include <cista/containers/pair.h>
#include <cista/containers/string.h>
#include <cista/containers/variant.h>
#include <cista/containers/vector.h>
#include <cstddef>
#include <string_view>

namespace urd
{

/// The containers of a record stored flat: cista's, which serialize as a whole. Its lists are flat sequence Stores
/// (urd::Store<urd::sequence<T>, urd::flat>, over cista's offset vector).
using flat_string = ::cista::offset::string;
template<typename... Ts>
using flat_variant = ::cista::offset::variant<Ts...>;
template<typename T>
using flat_optional = ::cista::optional<T>;
template<typename T1, typename T2>
using flat_pair = ::cista::pair<T1, T2>;

/// Whether T is one of the flat containers above.
template<typename T>
concept FlatVariant = detail::flat_variant_type<T>;
template<typename T>
concept FlatOptional = detail::flat_optional_type<T>;
template<typename T>
concept FlatPair = detail::flat_pair_type<T>;
/// The flat_variant of the indices of a type list's tags.
template<typename L>
using index_variant = boost::mp11::mp_apply<flat_variant, boost::mp11::mp_transform<index, L>>;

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

/// cista's offset vector (a flat sequence Store's) owns the elements it allocated (none where it reads a buffer it was
/// loaded from), and what they own.
template<typename T>
struct memory_of<::cista::offset::vector<T>>
{
    static std::size_t bytes(const ::cista::offset::vector<T>& held)
    { return (held.self_allocated_ ? held.allocated_size_ * sizeof(T) : std::size_t { 0 }) + detail::held_bytes(held); }
};

/// cista's vector is a value range: hashed, compared and ordered as its elements.
template<typename T, template<typename> typename Ptr, bool IndexPointers, typename SizeType, class Allocator>
inline constexpr bool value_range<::cista::basic_vector<T, Ptr, IndexPointers, SizeType, Allocator>> = true;

}  // namespace urd

#endif
