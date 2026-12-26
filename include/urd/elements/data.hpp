// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/concepts.hpp"
#include "urd/elements/less.hpp"

#include <boost/mp11/utility.hpp>
#include <cista/reflection/to_tuple.h>
#include <compare>

namespace urd
{

/// The base of a record that is not trivially copyable: moved, never copied by accident (urd::clone copies one).
struct move_only
{
    move_only() = default;
    move_only(const move_only&) = delete;
    move_only& operator=(const move_only&) = delete;
    move_only(move_only&&) noexcept = default;
    move_only& operator=(move_only&&) noexcept = default;
    ~move_only() = default;
};

/// The members cista serializes of every record with fields (cista_members_t), found by cista's argument-dependent
/// lookup for each data<T>: no record names them itself.
template<Record R>
    requires HasFields<R>
constexpr cista_members_t<R> cista_members(cista::members_tag<R> /*record*/) noexcept
{ return {}; }

/// Whether data<T> is a record urd reads: Serializable.
template<typename T>
concept stored_record = Serializable<data<T>>;

/// The record a store holds for T: data<T> where T has a stored record (stored_record), else a plain T (a Store of plain
/// values, read whole).
template<typename T>
using record_form_t = boost::mp11::mp_eval_if_c<!stored_record<T>, T, data, T>;

/// A record of T where a store holds it, handed out by value: what a lookup returns by default (stored_ref<T>).
/// Trivially copyable; the record must outlive it.
template<typename T>
class record_ref
{
    const record_form_t<T>* m_record;

public:
    explicit record_ref(const record_form_t<T>& record) noexcept : m_record(&record) {}

    [[nodiscard]] const record_form_t<T>& operator*() const noexcept { return *m_record; }

    [[nodiscard]] const record_form_t<T>* operator->() const noexcept { return m_record; }
};

/// What a lookup of a T hands out, by value (urd::record_at, a context's operator[] and at()): record_ref<T>, or for a
/// kind whose store keeps its records compressed, the form it declares (compressed_form<T>::ref: a row packed in its
/// slot, a reader over its bits).
template<typename T>
using compressed_ref_t = typename compressed_form<T>::ref;

template<typename T>
using stored_ref = boost::mp11::mp_eval_if_c<!CompressedKind<T>, record_ref<T>, compressed_ref_t, T>;

/// A field of a record, read through the stored_ref its store hands out (R): `(*ref).*Member`, in place, for a record
/// held whole (record_ref).
template<auto Member, typename R>
struct stored_field
{
    [[nodiscard]] static const member_type_t<Member>& read(const R& ref) { return (*ref).*Member; }
};

/// A field of a record or a builder itself (held outside a store, reached through its ref, or a builder read as its
/// record is: build_from of a builder's view): in place.
template<auto Member, typename R>
    requires Record<R> || Builder<R>
struct stored_field<Member, R>
{
    [[nodiscard]] static const member_type_t<Member>& read(const R& held) { return held.*Member; }
};

/// A field of a compressed record, read from the form its store hands out as its kind declares
/// (compressed_form<T>::read<Member>): by value or in place, as that read returns it.
template<auto Member, typename R>
    requires CompressedField<Member, R>
struct stored_field<Member, R>
{
    [[nodiscard]] static decltype(auto) read(const R& stored) { return compressed_form<kind_of_t<member_class_t<Member>>>::template read<Member>(stored); }
};

/// A record with identifying_members compares by them.
template<typename T>
    requires Identifiable<data<T>>
constexpr bool operator==(const data<T>& lhs, const data<T>& rhs)
{ return EqualTo<data<T>> {}(lhs, rhs); }

template<typename T>
    requires Identifiable<data<T>> && std::invocable<ThreeWayCompare<data<T>>, const data<T>&, const data<T>&>
constexpr std::strong_ordering operator<=>(const data<T>& lhs, const data<T>& rhs)
{ return ThreeWayCompare<data<T>> {}(lhs, rhs); }

}  // namespace urd
