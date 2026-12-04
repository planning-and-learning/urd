// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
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
/// `static constexpr auto identifying_members() noexcept { return urd::Members<&Data::a, &Data::b> {}; }`.
template<auto... Ms>
struct Members
{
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

namespace detail
{
/// The characters of Head followed by those of each of Parts, null-terminated.
template<fixed_string Head, const auto&... Parts>
struct joined_characters
{
    static constexpr auto characters = []
    {
        constexpr auto head = Head.view();
        auto result = std::array<char, (head.size() + ... + std::string_view(Parts).size()) + 1> {};
        auto out = std::ranges::copy(head, result.begin()).out;
        ((out = std::ranges::copy(std::string_view(Parts), out).out), ...);
        return result;
    }();
};
}  // namespace detail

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

/// The type of the data member `Member` points to.
template<typename T, typename C>
T member_type_of(T C::* /*member*/);
template<auto Member>
using member_type_t = decltype(member_type_of(Member));

/// The class whose data member `Member` points to.
template<typename T, typename C>
C member_class_of(T C::* /*member*/);
template<auto Member>
using member_class_t = decltype(member_class_of(Member));

/// A record's fields, in data order: what it is, under the names it is read and written by. A record declares them
/// once, `static constexpr auto fields() noexcept { return urd::Fields<urd::field<"lhs", &Data::lhs>, ...> {}; }`,
/// and its identifying members are their members (urd::members_of); serialization, printing and bindings iterate them
/// (urd::for_each_field), each field read through a view as `view.template member<F::member>()`.
template<typename... Fs>
struct Fields
{
};

/// The members of `fields`, as identifying_members gives them.
template<typename... Fs>
consteval auto members_of(Fields<Fs...> /*fields*/) noexcept
{ return Members<Fs::member...> {}; }

/// A record that declares its fields.
template<typename T>
concept HasFields = requires { T::fields(); };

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

/// Whether T is a record of named fields (data<T>::fields()), which urd's walkers read field by field; else a plain
/// value of its own, read member by member (or a kind of no record: a builder only).
template<typename T>
concept RecordFields = HasFields<data<T>>;

namespace detail
{
template<typename R>
inline constexpr bool data_record = false;
template<typename T>
inline constexpr bool data_record<data<T>> = true;

template<typename R>
inline constexpr bool record_builder = false;
template<typename T, typename C>
inline constexpr bool record_builder<builder<T, C>> = true;
}  // namespace detail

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
///   `static constexpr H none;`, the handle that names nothing: what the key's part holds (urd::key_value_of).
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

/// The members cista serializes of a record that declares its fields: its own key (where it holds one: HoldsIndex),
/// then its fields. `static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }`.
template<HasFields R>
constexpr auto cista_members_of() noexcept
{
    return []<typename... Fs>(Fields<Fs...> /*fields*/)
    {
        if constexpr (HoldsIndex<R>)
            return Members<&R::index, Fs::member...> {};
        else
            return Members<Fs::member...> {};
    }(R::fields());
}

/// Whether record T declares a field named `name`.
template<HasFields T>
consteval bool has_field(std::string_view name)
{
    return []<typename... Fs>(Fields<Fs...> /*fields*/, std::string_view wanted) { return ((Fs::name == wanted) || ...); }(T::fields(), name);
}

/// `f.template operator()<F>()` for each field F of record T, in order.
template<HasFields T, typename Function>
constexpr void for_each_field(const Function& f)
{
    [&]<typename... Fs>(Fields<Fs...> /*fields*/) { (f.template operator()<Fs>(), ...); }(T::fields());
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

namespace detail
{
template<typename L>
inline constexpr bool is_members_v = false;
template<auto... Ms>
inline constexpr bool is_members_v<Members<Ms...>> = true;
}  // namespace detail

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

/// @brief T names its members as a Members type (cista_members), so cista can serialize it.
template<typename T>
concept Serializable = requires { T::cista_members(); } && detail::is_members_v<decltype(T::cista_members())>;

/// @brief T names what identifies it itself, as a Members list (its identifying_members()).
template<typename T>
concept DeclaresIdentity = requires { T::identifying_members(); } && detail::is_members_v<decltype(T::identifying_members())>;

/// @brief T is identified by members: those it names (DeclaresIdentity), or, a record or a builder that names none,
/// all its fields (only a real subset is declared). Hash, EqualTo and Less then follow from them
/// (urd::identifying_members_of).
template<typename T>
concept Identifiable = DeclaresIdentity<T> || ((Record<T> || Builder<T>) && HasFields<T>);

/// The members that identify T, as a Members list.
template<Identifiable T>
constexpr auto identifying_members_of() noexcept
{
    if constexpr (DeclaresIdentity<T>)
        return T::identifying_members();
    else
        return members_of(T::fields());
}

/// @brief T names the members the known parts of its key are read from, beside what identifies it, as a Members list
/// (its key_members()): a row's relation, which its key() reads and which selects its slot, but does not identify it.
template<typename T>
concept DeclaresKeyMembers = requires { T::key_members(); } && detail::is_members_v<decltype(T::key_members())>;

/// The members the known parts of T's key are read from that do not identify it, as a Members list: those it names
/// (DeclaresKeyMembers), else none (a key of one part reads nothing from its record; a key read from identifying
/// members alone needs none either). A lookup writes them beside the identifying members (urd::map_lookup_children).
template<typename T>
constexpr auto key_members_of() noexcept
{
    if constexpr (DeclaresKeyMembers<T>)
        return T::key_members();
    else
        return Members<> {};
}

namespace detail
{

/// What identifies `x`, as one value that Hash, EqualTo and Less read: its identifying members, in order, as a tuple
/// (a data member by reference, a getter's result as the getter gives it).
template<Identifiable T>
constexpr auto identity(const T& x)
{
    return []<auto... Ms>(const T& of, Members<Ms...> /*members*/)
    { return std::tuple<decltype(std::invoke(Ms, of))...>(std::invoke(Ms, of)...); }(x, urd::identifying_members_of<T>());
}

/// What member M (a data member or a getter) gives of a T: what identity() holds of it.
template<typename T, auto M>
using member_read_t = decltype(std::invoke(M, std::declval<const T&>()));  // not invoke_result_t: T may be incomplete (a record naming itself)
template<typename T, typename Ms>
struct identity_of_members;

template<typename T, auto... Ms>
struct identity_of_members<T, Members<Ms...>>
{
    using type = std::tuple<member_read_t<T, Ms>...>;
};

/// The type identity() gives, named from the members: naming it instantiates neither identity() nor the tuple.
template<Identifiable T>
using identity_t = typename identity_of_members<T, decltype(urd::identifying_members_of<T>())>::type;

}  // namespace detail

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

template<typename T>
concept Enumeration = std::is_enum_v<T>;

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

namespace detail
{

/// Whether every identifying member of T is hashable, equality-comparable or ordered: what Hash, EqualTo and Less of T
/// require, folded over the members, so that no tuple of them is instantiated for a record (identity_t only names one).
template<typename T, auto... Ms>
consteval bool members_hashable(Members<Ms...> /*members*/)
{ return (Hashable<member_read_t<T, Ms>> && ...); }

template<typename T, auto... Ms>
consteval bool members_equality_comparable(Members<Ms...> /*members*/)
{ return (EqualityComparableByEqualTo<member_read_t<T, Ms>> && ...); }

template<typename T, auto... Ms>
consteval bool members_ordered(Members<Ms...> /*members*/)
{ return (OrderedByLess<member_read_t<T, Ms>> && ...); }

}  // namespace detail

/// U is what identifies T, given alone (its identity_t: data members by reference, as std::tie gives them, getters' results
/// as they give them), so a transparent lookup takes a U for a T.
template<typename U, typename T>
concept identity_of = Identifiable<T> && std::same_as<std::remove_cvref_t<U>, detail::identity_t<T>>;

namespace detail
{
template<typename T>
inline constexpr bool std_vector_type = false;
template<typename E, typename A>
inline constexpr bool std_vector_type<std::vector<E, A>> = true;

template<typename T>
inline constexpr bool std_optional_type = false;
template<typename E>
inline constexpr bool std_optional_type<std::optional<E>> = true;

template<typename T>
inline constexpr bool std_variant_type = false;
template<typename... Es>
inline constexpr bool std_variant_type<std::variant<Es...>> = true;

/// The std::variant a value derives from, found by deduction (a derived class binds to its base): what a child
/// (urd::child) is read as.
template<typename... Es>
void as_std_variant(const std::variant<Es...>&);

template<typename T>
concept DerivedFromStdVariant = requires(const T& held) { detail::as_std_variant(held); };

/// Whether T is a std::vector, a std::optional, or a std::variant or derived from one (a child): the containers a
/// builder holds.
template<typename T>
concept StdVector = std_vector_type<T>;
template<typename T>
concept StdOptional = std_optional_type<T>;
template<typename T>
concept StdVariant = std_variant_type<T> || DerivedFromStdVariant<T>;
}  // namespace detail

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
using optional_value_t = std::remove_cvref_t<decltype(*std::declval<const M&>())>;

}  // namespace urd
