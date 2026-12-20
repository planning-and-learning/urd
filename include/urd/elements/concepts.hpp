// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/concepts_detail.hpp"

#include <algorithm>
#include <array>
#include <boost/mp11/utility.hpp>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace urd
{

/// What Hash returns: 64 bits on every platform, so hashes are the same everywhere.
using hash_t = std::uint64_t;

/// std::isnan, also in constant evaluation, where std::isnan is constexpr only from C++23: every value but NaN
/// lies within [-infinity, infinity].
template<std::floating_point T>
constexpr bool is_nan(T value) noexcept
{
    constexpr auto infinity = std::numeric_limits<T>::infinity();
    return !(value >= -infinity && value <= infinity);
}

/// With T void (EqualTo<>, Hash<>, Less<>): transparent, by the type of what they are given.
template<typename T = void>
struct EqualTo;

template<typename T = void>
struct Hash;

template<typename T = void>
struct Less;

/// The members that identify a record: data members, const getters, or captureless lambdas over the record for a part
/// that is computed or held elsewhere (each read by std::invoke):
/// `using identifying_members = urd::Members<&Data::a, &Data::b>;`.
/// What member M (a data member or a getter) gives of a T: what identity() holds of it.
template<typename T, auto M>
using member_read_t = decltype(std::invoke(M, std::declval<const T&>()));  // not invoke_result_t: T may be incomplete (a record naming itself)

template<auto... Ms>
struct Members
{
    /// What the members give of a T, as a tuple: the type urd::identity gives (identity_t).
    template<typename T>
    using identity = std::tuple<member_read_t<T, Ms>...>;
};

/// A name as a template argument: the characters of a string literal, with its terminating null.
template<std::size_t N>
struct fixed_string
{
    // NOLINTNEXTLINE(cppcoreguidelines-avoid-c-arrays,google-explicit-constructor): a string literal, as written
    constexpr fixed_string(const char (&text)[N]) noexcept { std::ranges::copy(text, characters.begin()); }

    [[nodiscard]] constexpr std::string_view view() const noexcept { return { characters.data(), N - 1 }; }

    std::array<char, N> characters {};
};

/// `prefix` then `name`, as one name.
template<fixed_string Prefix, fixed_string Name>
consteval auto concatenated() noexcept
{
    constexpr auto prefix = Prefix.view();
    constexpr auto name = Name.view();
    auto result = std::array<char, prefix.size() + name.size() + 1> {};
    std::ranges::copy(name, std::ranges::copy(prefix, result.begin()).out);
    return result;
}

/// A name made of `Head` and the names `Parts` (each a tag's name: a string literal, a C string or a string_view), as
/// one name. A tag that is named after the tags it is made of declares so:
/// `static constexpr std::string_view name = urd::joined_name<"Atom", T::name, F::name>;`.
template<fixed_string Head, const auto&... Parts>
inline constexpr std::string_view joined_name { detail::joined_characters<Head, Parts...>::characters.data(),
                                                detail::joined_characters<Head, Parts...>::characters.size() - 1 };

/// A field of a record: its public name, the data member that holds it, and what the record promises of it, as the tags
/// a Store promises them (`urd::field<"effects", &Data::effects, urd::sorted, urd::unique>`: a list the record holds as
/// a set, which a library canonicalizes so before it interns the record).
template<fixed_string Name, auto Member, typename... Properties>
struct field
{
    /// The name, null-terminated (a template parameter object: it lives as long as the program).
    static constexpr std::string_view name = Name.view();
    /// The name as a C string (where a function takes one).
    static constexpr const char* c_name = Name.characters.data();
    static constexpr auto member = Member;
    /// The name after `Prefix` (set_lhs), null-terminated.
    template<fixed_string Prefix>
    static constexpr auto prefixed = concatenated<Prefix, Name>();
    /// Whether the record promises `Property` of this field.
    template<typename Property>
    static constexpr bool promises = (std::same_as<Property, Properties> || ...);
};

/// A field's promise that a known part of its record's key is read from it, beside what identifies the record
/// (`urd::field<"relation", &Data::relation, urd::key_part>`: a row's relation, which its key() reads and which selects
/// its slot, but does not identify it). A lookup by identity writes it beside the identifying fields.
struct key_part
{
};

/// The member type and the class of a pointer to a data member (a builtin type: no members of its own).
template<typename P>
struct member_pointer;

template<typename T, typename C>
struct member_pointer<T C::*>
{
    using member = T;
    using owner = C;
};

/// The type of the data member `Member` points to.
template<auto Member>
using member_type_t = typename member_pointer<std::remove_cv_t<decltype(Member)>>::member;

/// The class whose data member `Member` points to.
template<auto Member>
using member_class_t = typename member_pointer<std::remove_cv_t<decltype(Member)>>::owner;

/// A record's fields, in data order: what it is, under the names it is read and written by. A record declares them
/// once, `using fields = urd::Fields<urd::field<"lhs", &Data::lhs>, ...>;`, and its identifying members are their
/// members (members); serialization, printing and bindings iterate them (urd::for_each_field), each field read through
/// a view as `view.template member<F::member>()`.
template<typename... Fs>
struct Fields
{
    /// Their members, as identifying_members names them.
    using members = Members<Fs::member...>;

    /// Their members after Ps (a record's own key, which cista serializes first).
    template<auto... Ps>
    using members_after = Members<Ps..., Fs::member...>;
};

/// A record that declares its fields.
template<typename T>
concept HasFields = requires { typename T::fields; };

/// The stored form of a T: the record a Store holds for an index<T> and a view's data() reads. Specialize it per type;
/// it must be Serializable (cista_members() names its members as urd::Members). urd::index_view<T, C> reads it through
/// its context; urd::borrowed_view<T, C> points at one held outside a context, urd::owning_view<T, C> holds one,
/// urd::shared_view<T, C> shares one (urd/elements/view.hpp).
template<typename T>
struct data;

/// The mutable form of a T read through a context C, filled in place before T is stored or read (a state while it is
/// expanded, a denotation while it is computed). It has the members of its record data<T>, under the same names and in
/// the same order, each spelled as the counterpart of the record's: where the record holds a key of an interned kind,
/// the builder holds a child (urd::child: the key or a builder); a flat container std's of the counterparts of its
/// elements; a value as it is. A builder-only kind (urd::builder_only) has no record: its builder is all there is.
/// Specialize it per type; views read it as their record, urd::borrowed_view<T, C, builder<T,
/// C>> (or owning_view, shared_view), with the accessors of view_mixin<builder<T, C>, V>.
template<typename T, typename C>
struct builder;

/// Whether T is a record of named fields (typename data<T>::fields {}), which urd's walkers read field by field; else a plain
/// value of its own, read member by member (or a kind of no record: a builder only).
template<typename T>
concept RecordFields = HasFields<data<T>>;

/// Whether R is a record, data<T>.
template<typename R>
concept Record = detail::data_record<R>;

/// Whether R is a builder, builder<T, C>.
template<typename R>
concept Builder = detail::record_builder<R>;

/// The kind a record or a builder is of: T of data<T> and of builder<T, C>.
template<typename R>
struct kind_of;

template<typename T>
struct kind_of<data<T>>
{
    using type = T;
};

template<typename T, typename C>
struct kind_of<builder<T, C>>
{
    using type = T;
};

template<typename R>
using kind_of_t = typename kind_of<R>::type;

/// How the store of a kind T hands its records out where it keeps them compressed, in a form of its own (bits packed at
/// their widths, a node of a tree, a row of a pool) rather than as data<T>: declared once per kind, by specializing it,
/// by the library whose store it is, beside its tag (before its key is used: the key reads it). Unspecialized (empty),
/// a record is held whole: a lookup hands out a reference to its data<T> (record_ref), its fields are read in place and
/// its key is a number. A specialization declares
///
/// - `using ref = R;`: what a lookup hands out, by value (urd::stored_ref<T>), made from `context[key]`;
/// - `template<auto Member> static auto read(const R& stored);`: each field `Member` of data<T> read from it
///   (urd::stored_field), by value or in place as the form allows;
/// - and, only where its store names a record by a handle rather than a number, `using key_value = H;` and
///   `static constexpr H none;`, the handle that names nothing: what the key's part holds (urd::key_value_t).
template<typename T>
struct compressed_form
{
};

/// Whether the store of T keeps its records compressed (compressed_form<T> names what a lookup hands out).
template<typename T>
concept CompressedKind = requires { typename compressed_form<T>::ref; };

/// Whether the store of T names its compressed records by a handle of its own (compressed_form<T>::key_value).
template<typename T>
concept HandleKeyedKind = CompressedKind<T> && requires {
    typename compressed_form<T>::key_value;
    compressed_form<T>::none;
};

/// Whether `Member` is a field of a compressed record, read from R, what its store hands out (compressed_form::ref).
template<auto Member, typename R>
concept CompressedField = Record<member_class_t<Member>> && CompressedKind<kind_of_t<member_class_t<Member>>>
                          && std::same_as<R, typename compressed_form<kind_of_t<member_class_t<Member>>>::ref>;

/// The context a builder's children are read through: C of builder<T, C>.
template<typename R>
struct builder_context;

template<typename T, typename C>
struct builder_context<builder<T, C>>
{
    using type = C;
};

template<typename R>
using builder_context_t = typename builder_context<R>::type;

/// Whether R holds its own key in a member `index` (a stored record numbered by its store, its builder).
template<typename R>
concept HoldsIndex = requires(R& held) { held.index; };

/// Whether a record or a builder R holds its index in its member `index`, as a K.
template<typename R, typename K>
concept HoldsIndexOf = HoldsIndex<R> && std::same_as<std::remove_cv_t<member_type_t<&R::index>>, K>;

namespace detail
{
template<typename T>
using declared_cista_members_t = decltype(T::cista_members());  // cista's interface: a static function

template<typename T>
using field_members_t = typename T::fields::members;

template<typename R>
using keyed_field_members_t = typename R::fields::template members_after<&R::index>;
}  // namespace detail

/// The members cista serializes of T: those it names itself (a static cista_members(), cista's interface), else, for a
/// record with fields, its own key where it holds one (HoldsIndex), then its fields, which urd gives cista for every
/// record at once (urd::cista_members in urd/elements/data.hpp): no record names them.
template<typename T>
using cista_members_t =
    typename std::conditional_t<requires { T::cista_members(); },
                                boost::mp11::mp_defer<detail::declared_cista_members_t, T>,
                                std::conditional_t<Record<T> && HoldsIndex<T>,
                                                   boost::mp11::mp_defer<detail::keyed_field_members_t, T>,
                                                   boost::mp11::mp_defer<detail::field_members_t, std::conditional_t<Record<T>, T, void>>>>::type;

/// Whether record T declares a field named `name`.
template<HasFields T>
consteval bool has_field(std::string_view name)
{
    return []<typename... Fs>(Fields<Fs...> /*fields*/, std::string_view wanted) { return ((Fs::name == wanted) || ...); }(typename T::fields {}, name);
}

/// `f.template operator()<F>()` for each field F of record T, in order.
template<HasFields T, typename Function>
constexpr void for_each_field(const Function& f)
{
    [&]<typename... Fs>(Fields<Fs...> /*fields*/) { (f.template operator()<Fs>(), ...); }(typename T::fields {});
}

/// The name of a parameter of a function beside its view (a member's this), as C++ names it: what Python calls it by
/// (urd::python::bind_functions), as nanobind's nb::arg.
template<fixed_string Name>
struct arg
{
    /// The name as a C string.
    static constexpr const char* c_name = Name.characters.data();
};

/// A function of a view beyond its field getters: its public name, the function (a member of its mixin, or a free
/// function whose sole parameter is the view), and an arg per parameter, in order.
template<fixed_string Name, auto Function, typename... Args>
struct function
{
    /// The name as a C string (where a function takes one).
    static constexpr const char* c_name = Name.characters.data();
    static constexpr auto pointer = Function;

    /// Calls f with each arg, in order (urd::python::bind_functions: one nb::arg each).
    template<typename F>
    static constexpr decltype(auto) with_arguments(F&& f)
    { return std::forward<F>(f).template operator()<Args...>(); }
};

/// A view's functions beyond its field getters, under the names Python calls them by. A view mixin lists every member
/// it has besides self() and the field getters, and every free function over the view, once:
/// `static constexpr auto functions() noexcept { return urd::Functions<urd::function<"is_ground", &view_mixin::is_ground>, ...> {}; }`.
template<typename... Fs>
struct Functions
{
};

/// Two function lists as one, in order: a list extended where a condition holds (`if constexpr`), each entry named
/// only in the branch that keeps it.
template<typename... As, typename... Bs>
constexpr Functions<As..., Bs...> operator+(Functions<As...> /*a*/, Functions<Bs...> /*b*/) noexcept
{ return {}; }

/// A view whose mixin lists its functions.
template<typename V>
concept HasFunctions = requires { V::functions(); };

/// `f.template operator()<F>()` for each function F of view V, in order.
template<HasFunctions V, typename Function>
constexpr void for_each_function(const Function& f)
{
    [&]<typename... Fs>(Functions<Fs...> /*functions*/) { (f.template operator()<Fs>(), ...); }(V::functions());
}

/// Whether T empties itself in place, keeping what it owns (clear()).
template<typename T>
concept Clearable = requires(T& value) { value.clear(); };

/// Whether C reserves room for elements ahead (reserve(n)).
template<typename C>
concept Reserving = requires(C& container, std::size_t room) { container.reserve(room); };

/// Whether C gives the value of a key K (at(key)); C const for the const lookup.
template<typename C, typename K>
concept KeyedAccess = requires(C& container, const K& key) { container.at(key); };

/// Whether C gives the range of its elements equivalent to a key K (equal_range(key)), sorted or hashed.
template<typename C, typename K>
concept RangeLookup = requires(const C& container, const K& key) { container.equal_range(key); };

/// Whether Pair converts to a key K and a value V (pair.first, pair.second): std::pair<const K, V>, or what iterating
/// another map gives.
template<typename Pair, typename K, typename V>
concept KeyValuePair = requires(const Pair& pair) {
    K(pair.first);
    V(pair.second);
};

/// Whether a node handle holds a key and its value (a map's: mapped()), not a set's element.
template<typename Node>
concept MapNode = requires(Node& node) { node.mapped(); };

/// Whether a representation R names the builder of its rows (row_builder_type).
template<typename R>
concept NamesRowBuilder = requires { typename R::row_builder_type; };

/// Whether an order Compare compares a projection of its elements (Compare::projection).
template<typename Compare>
concept ProjectingOrder = requires { Compare::projection; };

/// Whether T names the members that own its memory (memory_members()), so that memory_of sums theirs.
template<typename T>
concept DeclaresMemoryMembers = requires { T::memory_members(); };

/// Whether T declares that it is copied (copyable(): it is trivially copyable, which its declaration checks).
template<typename T>
concept DeclaresCopyable = requires { T::copyable(); };

/// @brief cista serializes T by a Members list of its members (cista_members_t).
template<typename T>
concept Serializable = requires { typename cista_members_t<T>; } && detail::is_members_v<cista_members_t<T>>;

/// @brief T names what identifies it itself, as a Members list (its identifying_members).
template<typename T>
concept DeclaresIdentity = requires { typename T::identifying_members; } && detail::is_members_v<typename T::identifying_members>;

/// @brief T is identified by members: those it names (DeclaresIdentity), or, a record or a builder that names none,
/// all its fields (only a real subset is declared). Hash, EqualTo and Less then follow from them
/// (urd::identifying_members_t).
template<typename T>
concept Identifiable = DeclaresIdentity<T> || ((Record<T> || Builder<T>) && HasFields<T>);

namespace detail
{
template<typename T>
using declared_members_t = typename T::identifying_members;
}  // namespace detail

/// The members that identify T, as a Members list: those it names, else its fields'.
template<Identifiable T>
using identifying_members_t = typename std::
    conditional_t<DeclaresIdentity<T>, boost::mp11::mp_defer<detail::declared_members_t, T>, boost::mp11::mp_defer<detail::field_members_t, T>>::type;

/// What identifies `x`, as one value that Hash, EqualTo and Less read: its identifying members, in order, as a tuple
/// (a data member by reference, a getter's result as the getter gives it).
template<Identifiable T>
constexpr auto identity(const T& x)
{
    return []<auto... Ms>(const T& of, Members<Ms...> /*members*/)
    { return std::tuple<member_read_t<T, Ms>...>(std::invoke(Ms, of)...); }(x, identifying_members_t<T> {});
}

/// The type identity() gives, named from the members: naming it instantiates neither identity() nor the tuple.
template<Identifiable T>
using identity_t = typename identifying_members_t<T>::template identity<T>;

/// Whether a range's elements, in the order it iterates them, are its value: Hash, EqualTo and Less then follow from
/// its elements'. True for the standard containers that keep an order of their own; a container type opts in by
/// specializing it (a hash table does not: its order is not its contents').
template<typename R>
inline constexpr bool value_range = false;
template<typename T, std::size_t N>
inline constexpr bool value_range<std::array<T, N>> = true;
template<typename T, typename Allocator>
inline constexpr bool value_range<std::vector<T, Allocator>> = true;
template<typename Key, typename Compare, typename Allocator>
inline constexpr bool value_range<std::set<Key, Compare, Allocator>> = true;
template<typename Key, typename T, typename Compare, typename Allocator>
inline constexpr bool value_range<std::map<Key, T, Compare, Allocator>> = true;
template<typename T, std::size_t Extent>
inline constexpr bool value_range<std::span<T, Extent>> = true;

/// A hasher H of T, an equality E of Lhs and Rhs, an order C of Lhs and Rhs: what a container takes as its predicates.
template<typename H, typename T>
concept HashFor = requires(const H& hash, const T& value) {
    { hash(value) } -> std::same_as<hash_t>;
};
template<typename E, typename Lhs, typename Rhs = Lhs>
concept EqualToFor = requires(const E& equal_to, const Lhs& lhs, const Rhs& rhs) {
    { equal_to(lhs, rhs) } -> std::same_as<bool>;
};
template<typename C, typename Lhs, typename Rhs = Lhs>
concept LessFor = requires(const C& less, const Lhs& lhs, const Rhs& rhs) {
    { less(lhs, rhs) } -> std::same_as<bool>;
};

template<typename T>
concept Hashable = HashFor<Hash<std::remove_cvref_t<T>>, T>;

template<typename T>
concept EqualityComparableByEqualTo = EqualToFor<EqualTo<std::remove_cvref_t<T>>, T>;

template<typename T>
concept OrderedByLess = LessFor<Less<std::remove_cvref_t<T>>, T>;

/// U is what identifies T, given alone (its identity_t: data members by reference, as std::tie gives them, getters' results
/// as they give them), so a transparent lookup takes a U for a T.
template<typename U, typename T>
concept identity_of = Identifiable<T> && std::same_as<std::remove_cvref_t<U>, identity_t<T>>;

/// Whether T is a sequence Store (urd::Store<urd::sequence<V>, ...>), a std::optional, or a std::variant or derived from
/// one (a child): the containers a builder holds. Its lists are sequence Stores only: a std::vector is none.
template<typename T>
concept SequenceStore = detail::sequence_store_type<T>;
/// Whether T is a flat sequence Store (urd::Store<urd::sequence<V>, urd::flat, ...>): a stored record's list, packed with
/// it (cista's offset vector). A record's lists are flat sequence Stores only.
template<typename T>
concept FlatSequenceStore = detail::flat_sequence_store_type<T>;
template<typename T>
concept StdOptional = detail::std_optional_type<T>;
template<typename T>
concept StdVariant = detail::std_variant_type<T> || detail::DerivedFromStdVariant<T>;

/// Whether M is an optional value: std::optional, or cista's.
template<typename M>
concept optional_value = requires(const M& member) {
    { member.has_value() } -> std::convertible_to<bool>;
    *member;
};

/// Whether M is a pair: std::pair, or cista's.
template<typename M>
concept pair_value = requires(const M& member) {
    typename M::first_type;
    typename M::second_type;
    member.first;
    member.second;
};

/// Whether M is a variant: std::variant, or cista's, each visited by its own visit (found by ADL).
template<typename M>
concept variant_value = requires(const M& member) {
    { member.index() } -> std::convertible_to<std::size_t>;
    visit([](const auto&) {}, member);
};

/// Whether R looks up a key K by its order (lower_bound(key), upper_bound(key): the range of elements equivalent to
/// it): a sorted container whose order takes K, or a range read from one (urd::transformed_range of a container).
template<typename R, typename K>
concept OrderedLookup = requires(const R& range, const K& key) {
    range.lower_bound(key);
    range.upper_bound(key);
};

/// The value type of an optional value.
template<optional_value M>
using optional_value_t = std::remove_cvref_t<std::iter_reference_t<const M>>;

/// What urd keeps of a kind, declared at its tag, the one place that says it (`using storage = urd::interned;`); declared
/// only (a tag names them, nothing reads their members):
/// - interned: its records live in a store, which numbers them (data<T> holds its key): a child of it is its key or a
///   builder of its own;
/// - builder_only: it has no record (no data<T>), only a builder that is filled, viewed and pooled: a child of it is a
///   builder.
struct interned;
struct builder_only;

/// Whether tag T declares what urd keeps of it (its member `storage`: urd::interned or urd::builder_only).
template<typename T>
concept DeclaresStorage = requires { typename T::storage; };

/// Whether kind T is interned (its tag declares `using storage = urd::interned;`): stored, referred to by key.
template<typename T>
concept InternedKind = std::same_as<typename T::storage, interned>;

/// Whether kind T is builder-only (its tag declares `using storage = urd::builder_only;`): no record, only a builder.
template<typename T>
concept BuilderOnlyKind = std::same_as<typename T::storage, builder_only>;

/// How the elements of a record's member Member are read where each is a child or a plain value by its position, as the
/// record and its context say (a row's values: by its relation's column types). Specialized beside the record, with
/// `child_type` (the key a child element holds), `is_child(stored, context, position)` (stored: the record in any of its
/// stored forms, urd::stored_field), `child(element)` (the key an element holds) and `element(child_type)` (an element
/// holding a key). urd's builders read such a member element by element (build_from: a child as the view it names).
template<auto Member>
struct element_children
{
};

/// Whether the elements of member Member are children or plain values by their position (element_children).
template<auto Member>
concept HasElementChildren = requires { typename element_children<Member>::child_type; };

}  // namespace urd
