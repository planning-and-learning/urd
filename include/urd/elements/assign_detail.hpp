// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The machinery behind urd/elements/assign.hpp. Only urd's own headers include it.

#pragma once

#include "urd/elements/child.hpp"
#include "urd/elements/clone.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/flat_containers.hpp"
#include "urd/elements/handle.hpp"
#include "urd/elements/index.hpp"
#include "urd/elements/view_detail.hpp"

#include <boost/mp11/algorithm.hpp>
#include <boost/mp11/list.hpp>
#include <cista/containers/variant.h>
#include <concepts>
#include <cstddef>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace urd
{
// Defined in urd/elements/assign.hpp: what an insert's or a lookup's result is read as.
struct missing_key;

template<typename U>
key<U> inserted_index(key<U> at) noexcept;

template<typename T, typename C, typename K>
K inserted_index(const index_view<T, C, K>& view) noexcept;

template<typename A>
auto inserted_index(const std::pair<A, bool>& inserted) noexcept;

namespace detail
{
/// The key map of urd::assign: a child is written its key as it is.
struct key_as_it_is
{
    template<typename K>
    K operator()(const K& key) const noexcept
    { return key; }
};

/// What an insert or a lookup gave, as the key K: the key itself, or the index an insert's result names
/// (urd::inserted_index); none for a key a lookup did not find (urd::missing_key, or an empty lookup result).
template<typename K, typename R>
K as_key(const R& inserted)
{
    using Result = std::remove_cvref_t<R>;
    if constexpr (std::same_as<Result, K>)
        return inserted;
    else if constexpr (std::same_as<Result, missing_key>)
        return K {};
    else if constexpr (StdOptional<Result>)  // a lookup's result: the optional of what it found
        return inserted.has_value() ? detail::as_key<K>(*inserted) : K {};
    else
        return urd::inserted_index(inserted);
}

/// What a child's form holds, as a key function takes it: its key (interned) or its builder (built; writable where the
/// child is, so that an insert or a lookup writes its key back into it).
template<Key K>
const K& form_of(const K& interned) noexcept
{ return interned; }  // NOLINT(bugprone-return-const-ref-from-parameter): called with a child's form held, never a temporary

template<typename U, typename C>
const builder<U, C>& form_of(const handle<builder<U, C>>& built) noexcept
{ return *built; }

template<typename U, typename C>
builder<U, C>& form_of(handle<builder<U, C>>& built) noexcept
{ return *built; }

/// The tag the fallback overload of write takes (any value, as its operator= takes the source): every other overload
/// takes writes, which derives from it, so a call prefers them where both apply.
struct writes_any
{
};

/// The tag every overload of write takes: a call of write names it, so that it finds, by ADL, the overloads declared
/// after the call (the overloads call each other, element by element).
struct writes : writes_any
{
};

/// Whether an S (const where it is read, as the source of urd::assign is; writable where its children are given their
/// keys back, as a builder is by an insert) is written into a B, each key passed through a Map (write).
template<typename B, typename S, typename Map>
concept Writes = requires(B& into, S& source, Map& map) { write(into, source, map, writes {}); };

/// M as S holds it: const where S is.
template<typename S, typename M>
using as_held_by = std::conditional_t<std::is_const_v<S>, const M, M>;

/// Whether B and S are of different types (S's constness aside): every overload of write but the one for a value of its
/// own type.
template<typename B, typename S>
concept Distinct = !std::same_as<B, std::remove_const_t<S>>;

/// Whether S is a variant whose alternatives are written one by one (a flat_variant or a std::variant; a child is
/// written as itself).
template<typename S>
concept VariantSource = FlatVariant<std::remove_const_t<S>> || (StdVariant<std::remove_const_t<S>> && !Child<std::remove_const_t<S>>);

/// Whether B is a std::variant written alternative by alternative (a child, which is one too, is written as a child).
template<typename B>
concept VariantTarget = StdVariant<B> && !Child<B>;

/// The alternatives of a variant, as a boost::mp11 list.
template<typename V>
using alternatives_of = boost::mp11::mp_rename<std::remove_const_t<V>, boost::mp11::mp_list>;

/// The alternative at I of a variant source: cista's or std's.
template<std::size_t I, typename S>
decltype(auto) alternative_at(S& source)
{
    if constexpr (FlatVariant<std::remove_const_t<S>>)
        return cista::get<I>(source);
    else
        return std::get<I>(source);
}

/// Whether each field of a B is written from the field of an S of the same position (their names checked where written).
template<typename B, typename S, typename Map>
consteval bool fields_write()
{
    return []<typename... Bs, typename... Ss>(Fields<Bs...> /*target*/, Fields<Ss...> /*source*/)
    {
        if constexpr (sizeof...(Bs) != sizeof...(Ss))
            return false;
        else
            return (Writes<member_type_t<Bs::member>, as_held_by<S, member_type_t<Ss::member>>, Map> && ...);
    }(typename B::fields {}, typename std::remove_const_t<S>::fields {});
}

/// Whether the variant S is written alternative by alternative, at the same position, into the variant B.
template<typename B, typename S, typename Map>
consteval bool positionally_writes()
{
    return []<typename... Bs, typename... Ss>(boost::mp11::mp_list<Bs...> /*target*/, boost::mp11::mp_list<Ss...> /*source*/)
    {
        if constexpr (sizeof...(Bs) != sizeof...(Ss))
            return false;
        else
            return (Writes<Bs, as_held_by<S, Ss>, Map> && ...);
    }(alternatives_of<B> {}, alternatives_of<S> {});
}

/// Whether each alternative of the variant S is written into the variant B as a whole.
template<typename B, typename S, typename Map>
consteval bool alternatives_write()
{
    return []<typename... Ss>(boost::mp11::mp_list<Ss...> /*source*/) { return (Writes<B, as_held_by<S, Ss>, Map> && ...); }(alternatives_of<S> {});
}

/// The first alternative of the variant B an S is written into (B's alternative count where none takes it).
template<typename B, typename S, typename Map>
consteval std::size_t taking_alternative()
{
    return []<typename... Bs>(boost::mp11::mp_list<Bs...> /*target*/)
    {
        constexpr bool takes[] = { Writes<Bs, S, Map>... };
        for (std::size_t i = 0; i < sizeof...(Bs); ++i)
            if (takes[i])
                return i;
        return sizeof...(Bs);
    }(alternatives_of<B> {});
}

/// The fields of B written from those of S, in step (the same names, in the same order).
template<typename B, typename S, typename Map>
void write_fields(B& into, S& source, Map& map)
{
    [&]<typename... Bs, typename... Ss>(Fields<Bs...> /*target*/, Fields<Ss...> /*source*/)
    {
        static_assert(((Bs::name == Ss::name) && ...), "urd: a builder's fields are its record's, in order");
        (write(into.*Bs::member, source.*Ss::member, map, writes {}), ...);
    }(typename B::fields {}, typename std::remove_const_t<S>::fields {});
}

/// Whether a value of type B is the record of a value kind (one that declares no storage: held by value, never stored
/// on its own), whose fields may hold keys of stored kinds.
template<typename B>
concept ValueRecord = Record<B> && !DeclaresStorage<kind_of_t<B>>;

/// A value of its own type, in place: a child copied into its own (urd::clone_into) where keys are written as they are,
/// else written its key, mapped (a builder is its holder's: std::bad_variant_access); likewise a key of a stored record
/// (resolving: a label's is written as it is), mapped where keys are not written as they are (a key a value kind's
/// record holds) and none as none; a value kind's record, where keys
/// are mapped, field by field (each key in it mapped); a value with fields field by field (assign_value: a move-only
/// record too, its buffers kept); anything else assigned.
template<typename B, typename S, typename Map>
    requires std::same_as<B, std::remove_const_t<S>> && (Child<B> || std::is_copy_assignable_v<B> || HasFields<B>)
void write(B& into, S& source, Map& map, writes /*tag*/)
{
    if constexpr (Child<B> && std::same_as<Map, key_as_it_is>)
        urd::clone_into(source, into);
    else if constexpr (Child<B>)
        write(into, std::get<typename B::key_type>(source), map, writes {});
    else if constexpr (Key<B> && resolving<B> && !std::same_as<Map, key_as_it_is>)
        into = source == B {} ? B {} : detail::as_key<B>(map(source));
    else if constexpr (ValueRecord<B> && !std::same_as<Map, key_as_it_is>)
        detail::write_fields(into, source, map);
    else
        detail::assign_value(source, into);
}

/// A child from its key: empty from the none key, else what `map` gives for it (a key, a view).
template<Child B, typename K, typename Map>
    requires std::same_as<std::remove_const_t<K>, typename B::key_type> && requires(B& into, K& source, Map& map) { into = map(source); }
void write(B& into, K& source, Map& map, writes /*tag*/)
{
    if (source == std::remove_const_t<K> {})
        into = B {};
    else
        into = map(source);
}

/// A child from a child of the same kind and key read through another context: its key (a builder is its holder's).
template<Child B, typename S, typename Map>
    requires Child<std::remove_const_t<S>> && Distinct<B, S> && std::same_as<typename B::kind_type, typename std::remove_const_t<S>::kind_type>
             && std::same_as<typename B::key_type, typename std::remove_const_t<S>::key_type>
void write(B& into, S& source, Map& map, writes /*tag*/)
{ write(into, std::get<typename B::key_type>(source), map, writes {}); }

/// A child from anything else it is assigned: the view of an interned record or an insert's result (its key), a handle.
template<Child B, typename S, typename Map>
    requires Distinct<B, S> && (!Key<std::remove_const_t<S>>) && (!Child<std::remove_const_t<S>>) && requires(B& into, S& source) { into = source; }
void write(B& into, S& source, Map& /*map*/, writes /*tag*/)
{ into = source; }

/// A builder from its record: its own index where both hold one, then each field from the record's of the same position.
template<Builder B, typename S, typename Map>
    requires Record<std::remove_const_t<S>> && std::same_as<kind_of_t<B>, kind_of_t<std::remove_const_t<S>>> && (fields_write<B, S, Map>())
void write(B& into, S& source, Map& map, writes /*tag*/)
{
    if constexpr (SelfIndexed<kind_of_t<B>> && HoldsIndex<B>)
        into.index = source.index;
    detail::write_fields(into, source, map);
}

/// A record from its builder: each field from the builder's of the same position (a child as the key `map` gives for
/// what it holds); the record's own index as it is.
template<Record B, typename S, typename Map>
    requires Builder<std::remove_const_t<S>> && std::same_as<kind_of_t<B>, kind_of_t<std::remove_const_t<S>>> && (fields_write<B, S, Map>())
void write(B& into, S& source, Map& map, writes /*tag*/)
{ detail::write_fields(into, source, map); }

/// A key from a child: the key `map` gives for what the child holds (detail::form_of: its key, or its builder, writable
/// where the child is), as an insert's or a lookup's result names it (detail::as_key). An empty child (the none key)
/// where `map` takes a builder (an insert or a lookup, not a copy of keys as they are): its kind's empty record, as an
/// empty builder of it gives it, so that a field not set is the empty one of its kind.
template<Key B, typename S, typename Map>
    requires Child<std::remove_const_t<S>>
void write(B& into, S& source, Map& map, writes /*tag*/)
{
    using Held = std::remove_const_t<S>;
    using Empty = builder<typename Held::kind_type, typename Held::context_type>;
    std::visit(
        [&]<typename Form>(Form& form)
        {
            if constexpr (Key<std::remove_const_t<Form>> && std::invocable<Map&, Empty&>)
            {
                if (form == std::remove_const_t<Form> {})
                {
                    auto empty = Empty {};
                    into = detail::as_key<B>(map(empty));
                    return;
                }
            }
            into = detail::as_key<B>(map(detail::form_of(form)));
        },
        source);
}

/// A sequence Store from a range: element by element in place (its elements, their buffers and handles kept), its surplus
/// erased.
template<SequenceStore B, std::ranges::input_range S, typename Map>
    requires Distinct<B, S> && Writes<typename B::value_type, std::remove_reference_t<std::ranges::range_reference_t<S&>>, Map>
void write(B& into, S& source, Map& map, writes /*tag*/)
{
    auto size = std::size_t { 0 };
    for (auto&& element : source)
    {
        if (size == into.size())
            into.emplace_back();
        write(into[size++], element, map, writes {});
    }
    into.erase(into.begin() + static_cast<std::ptrdiff_t>(size), into.end());
}

/// A flat sequence Store from a sized range (a builder's sequence Store, a Store of children): element by element.
template<FlatSequenceStore B, std::ranges::sized_range S, typename Map>
    requires Distinct<B, S> && Writes<typename B::value_type, std::remove_reference_t<std::ranges::range_reference_t<S&>>, Map>
void write(B& into, S& source, Map& map, writes /*tag*/)
{
    using size_type = typename B::size_type;
    into.resize(static_cast<size_type>(std::ranges::size(source)));
    auto at = size_type { 0 };
    for (auto&& element : source)
        write(into[at++], element, map, writes {});
}

/// A std::optional from an optional: none from none, else its element.
template<StdOptional B, typename S, typename Map>
    requires Distinct<B, S> && optional_value<std::remove_const_t<S>> && Writes<typename B::value_type, std::remove_reference_t<std::iter_reference_t<S>>, Map>
void write(B& into, S& source, Map& map, writes /*tag*/)
{
    if (!source.has_value())
    {
        into.reset();
        return;
    }
    if (!into.has_value())
        into.emplace();
    write(*into, *source, map, writes {});
}

/// A std::optional from what its element takes.
template<StdOptional B, typename S, typename Map>
    requires Distinct<B, S> && (!optional_value<std::remove_const_t<S>>) && Writes<typename B::value_type, S, Map>
void write(B& into, S& source, Map& map, writes /*tag*/)
{
    if (!into.has_value())
        into.emplace();
    write(*into, source, map, writes {});
}

/// A flat_optional from a std::optional: none from none, else its element.
template<FlatOptional B, typename S, typename Map>
    requires StdOptional<std::remove_const_t<S>>
             && Writes<std::remove_cvref_t<std::iter_reference_t<B>>, as_held_by<S, typename std::remove_const_t<S>::value_type>, Map>
void write(B& into, S& source, Map& map, writes /*tag*/)
{
    if (!source.has_value())
    {
        into.reset();
        return;
    }
    auto value = std::remove_cvref_t<std::iter_reference_t<B>>();
    write(value, *source, map, writes {});
    into = std::move(value);
}

/// A pair from a pair (std's or cista's either way), part by part.
template<typename B, typename S, typename Map>
    requires pair_value<B> && pair_value<std::remove_const_t<S>> && Distinct<B, S>
             && Writes<typename B::first_type, as_held_by<S, typename std::remove_const_t<S>::first_type>, Map>
             && Writes<typename B::second_type, as_held_by<S, typename std::remove_const_t<S>::second_type>, Map>
void write(B& into, S& source, Map& map, writes /*tag*/)
{
    write(into.first, source.first, map, writes {});
    write(into.second, source.second, map, writes {});
}

/// A std::variant from a variant of as many alternatives (a record's flat_variant), at the same position (kept where
/// it holds that alternative already).
template<VariantTarget B, VariantSource S, typename Map>
    requires Distinct<B, S> && (positionally_writes<B, S, Map>())
void write(B& into, S& source, Map& map, writes /*tag*/)
{
    const auto at = [&]<std::size_t I>(std::integral_constant<std::size_t, I> /*at*/)
    {
        if (into.index() != I)
            into.template emplace<I>();
        write(std::get<I>(into), detail::alternative_at<I>(source), map, writes {});
    };
    [&]<std::size_t... I>(std::index_sequence<I...> /*alternatives*/)
    {
        static_cast<void>(((source.index() == I && (at(std::integral_constant<std::size_t, I> {}), true)) || ...));
    }(std::make_index_sequence<std::variant_size_v<B>> {});
}

/// A std::variant from a variant of other alternatives: the alternative the source holds, as one source.
template<VariantTarget B, VariantSource S, typename Map>
    requires Distinct<B, S> && (!positionally_writes<B, S, Map>()) && (alternatives_write<B, S, Map>())
void write(B& into, S& source, Map& map, writes /*tag*/)
{
    visit([&](auto& alternative) { write(into, alternative, map, writes {}); }, source);
}

/// A std::variant from anything else: into the first alternative that takes it (kept where it holds that one).
template<VariantTarget B, typename S, typename Map>
    requires Distinct<B, S> && (!VariantSource<S>) && (taking_alternative<B, S, Map>() < std::variant_size_v<B>)
void write(B& into, S& source, Map& map, writes /*tag*/)
{
    constexpr auto at = detail::taking_alternative<B, S, Map>();
    if (into.index() != at)
        into.template emplace<at>();
    write(std::get<at>(into), source, map, writes {});
}

/// A flat_variant from a std::variant of as many alternatives, at the same position.
template<FlatVariant B, typename S, typename Map>
    requires StdVariant<std::remove_const_t<S>> && (!Child<std::remove_const_t<S>>) && (positionally_writes<B, S, Map>())
void write(B& into, S& source, Map& map, writes /*tag*/)
{
    const auto at = [&]<std::size_t I>(std::integral_constant<std::size_t, I> /*at*/)
    {
        auto value = boost::mp11::mp_at_c<alternatives_of<B>, I>();
        write(value, std::get<I>(source), map, writes {});
        into = std::move(value);
    };
    [&]<std::size_t... I>(std::index_sequence<I...> /*alternatives*/)
    {
        static_cast<void>(((source.index() == I && (at(std::integral_constant<std::size_t, I> {}), true)) || ...));
    }(std::make_index_sequence<boost::mp11::mp_size<alternatives_of<B>>::value> {});
}

/// Any other value, as its operator= takes the source (a library's own type says what it takes by its operator=).
template<typename B, typename S, typename Map>
    requires Distinct<B, S> && requires(B& into, S& source) { into = source; }
void write(B& into, S& source, Map& /*map*/, writes_any /*tag*/)
{ into = source; }

template<typename B, typename T>
concept ChildOfKind = Child<B> && std::same_as<typename B::kind_type, T>;

/// Whether an alternative is a child of kind T, as boost::mp11 asks it.
template<typename T>
struct is_child_of_kind
{
    template<typename B>
    using fn = std::bool_constant<ChildOfKind<B, T>>;
};
}  // namespace detail
}  // namespace urd
