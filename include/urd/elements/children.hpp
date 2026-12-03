// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/builder.hpp"
#include "urd/elements/child_view.hpp"
#include "urd/elements/clone.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/flat.hpp"
#include "urd/elements/index.hpp"
#include "urd/elements/keyed.hpp"
#include "urd/elements/view.hpp"
#include "urd/elements/walk.hpp"
#include "urd/traits.hpp"

#include <boost/mp11/algorithm.hpp>
#include <concepts>
#include <cstddef>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <tuple>
#include <initializer_list>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

/// The children of a record of element type T: every key<U> with U in the type list Types (a boost::mp11 list),
/// found anywhere in the record's cista members: directly, in (nested) flat vectors, as a variant's alternative, in an
/// optional or a pair (std's or cista's, as urd::resolution reads them), or inside a member that names cista members
/// itself (urd::Serializable). U may be T: a key<T> nested in any of these shapes is a child (an (and (and ...))).
/// Only a direct member of type key<T> is not: that is the record's own handle. A direct key<T> member that links
/// to another record of type T (a parent) is therefore not a child either; nest it (an optional, say) to make it one.
/// They are handed out as the views their context makes, context.view(index) (urd::resolves), so callers never handle
/// raw indices. urd::map_variant_children instead hands out each variant slot whole (urd::resolve of it), so that a
/// callback may replace it by another alternative.
///
/// A builder's children are its urd::child members (an index, a built builder, or a record not interned yet), found in
/// the same shapes as std's containers and builders held in place: urd::map_children of a builder writes its record with
/// each child replaced by an index, and urd::insert interns a builder so (its built children first).
namespace urd
{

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

/// Whether T is a record of named fields (data<T>::fields()), which urd's walkers read field by field; else a plain
/// value of its own, read member by member.
template<typename T>
concept RecordFields = requires { data<T>::fields(); };

/// The built form of a record's member of type M, read through C: the type a builder holds for it, every builder
/// field being the built form of its record's (urd::builder), the mirror of how it is written back (assign_member): a
/// record's key (key<T> of a stored record) a child, a record held in place (data<T>) its builder, a flat container its
/// std counterpart of built forms (flat_vector, flat_optional, flat_pair, flat_variant: std::vector, std::optional,
/// std::pair, std::variant), anything else as it is (a value: a number, a flat_string, a plan, a key of no record). C is
/// the repository that holds the member's records. Each form also says how a record's member is written into it, in
/// place (assign: into a builder's own value, a pooled one, whose buffers are kept: nothing is allocated once they have
/// grown; a key its interned child, a record its builder; the bind_builder setters' conversion), which needs no context,
/// as no child holds one; a library that specializes built_form for a member of its own gives both, or its type alone
/// where the member is made only through its context: then nothing that holds it is made from a record either
/// (made_from_record).
template<typename M, typename C>
struct built_form
{
    using type = M;

    static void assign(const M& value, M& into) { detail::assign_value(value, into); }
};

template<typename M, typename C>
using built_t = typename built_form<M, C>::type;

/// Whether a member of type M is made from a record's (built_form<M, C>::assign): not where its built form, or one of
/// its parts', is made only through its context.
template<typename M, typename C>
concept made_from_record = requires(const M& value, built_t<M, C>& into) { built_form<M, C>::assign(value, into); };

namespace detail
{
/// Whether each field of builder<T, C> is made from its record's.
template<typename T, typename C>
consteval bool fields_made_from_record()
{
    return []<typename... Ds>(Fields<Ds...> /*record*/) { return (made_from_record<member_type_t<Ds::member>, C> && ...); }(data<T>::fields());
}
}  // namespace detail

/// Whether an element of built form E is assigned from S (its operator=: a key, a view, an insert's result, a handle,
/// a value of its type, a container of such, as the element's form takes it).
template<typename E, typename S>
concept AssignableFrom = requires(E& element, const S& source) { element = source; };

/// The built form of a flat_vector: a std::vector of its elements' built forms, assigned from any range of what an
/// element takes (a record's flat container, a list of keys or views), element by element in place (its elements kept:
/// their buffers and handles reused), and extended by push_back from anything an element takes or a record's member of
/// its type.
template<typename M, typename C>
class children : public std::vector<built_t<M, C>>
{
public:
    using vector_type = std::vector<built_t<M, C>>;

    using vector_type::vector_type;
    using vector_type::push_back;

    children() = default;

    /// Its elements as a std::vector holds them (moved in).
    children& operator=(vector_type&& other)
    {
        vector_type::operator=(std::move(other));
        return *this;
    }

    /// Its elements listed in place.
    children& operator=(std::initializer_list<built_t<M, C>> elements)
    {
        vector_type::operator=(elements);
        return *this;
    }

    template<std::ranges::input_range R>
        requires(!std::same_as<std::remove_cvref_t<R>, children> && !std::same_as<std::remove_cvref_t<R>, vector_type>
                 && AssignableFrom<built_t<M, C>, std::ranges::range_value_t<R>>)
    children& operator=(const R& source)
    {
        auto size = std::size_t { 0 };
        for (const auto& element : source)
        {
            if (size == this->size())
                this->emplace_back();
            (*this)[size++] = element;
        }
        this->resize(size);
        return *this;
    }

    template<typename S>
        requires(!std::same_as<std::remove_cvref_t<S>, built_t<M, C>> && AssignableFrom<built_t<M, C>, S>)
    void push_back(const S& source)
    { this->emplace_back() = source; }

    /// An element made from a record's member of its type (a record's own data: its builder filled from it).
    void push_back(const M& source)
        requires(!std::same_as<M, built_t<M, C>> && !AssignableFrom<built_t<M, C>, M> && made_from_record<M, C>)
    { built_form<M, C>::assign(source, this->emplace_back()); }
};

/// The built form of a flat_optional: a std::optional of its element's built form, assigned from an optional of what
/// the element takes (none: none), or from what the element takes (then it holds one).
template<typename M, typename C>
class optional_child : public std::optional<built_t<M, C>>
{
public:
    using optional_type = std::optional<built_t<M, C>>;

    using optional_type::optional_type;

    optional_child() = default;

    template<typename S>
        requires(!std::same_as<std::remove_cvref_t<S>, optional_child> && AssignableFrom<built_t<M, C>, S>)
    optional_child& operator=(const S& source)
    {
        if (!this->has_value())
            this->emplace();
        **this = source;
        return *this;
    }

    template<typename O>
        requires(!std::same_as<std::remove_cvref_t<O>, optional_child> && optional_value<O> && AssignableFrom<built_t<M, C>, typename O::value_type>)
    optional_child& operator=(const O& source)
    {
        if (!source.has_value())
            this->reset();
        else
            *this = *source;
        return *this;
    }
};

/// The built form of a flat_variant: a std::variant of its alternatives' built forms (std::get, std::visit read it),
/// assigned from a flat_variant of the same alternatives (each alternative into its position, kept where it holds that
/// one already), from what one alternative takes (the first alternative that takes it), or from another variant of such
/// sources (the one it holds).
template<typename C, typename... Ms>
class variant_child : public std::variant<built_t<Ms, C>...>
{
public:
    using variant_type = std::variant<built_t<Ms, C>...>;

    using variant_type::variant_type;

    variant_child() = default;

    /// Whether an alternative's built form E is assigned from S (as an lvalue: AssignableFrom).
    template<typename S>
    struct takes
    {
        template<typename E>
        using fn = std::bool_constant<AssignableFrom<E, S>>;
    };

    variant_child& operator=(const flat_variant<Ms...>& source)
    {
        source.apply(
            [&]<typename A>(const A& alternative)
            {
                constexpr auto at = boost::mp11::mp_find<boost::mp11::mp_list<Ms...>, A>::value;
                if (this->index() != at)
                    this->template emplace<at>();
                std::get<at>(*this) = alternative;
            });
        return *this;
    }

    template<typename S>
        requires(!std::same_as<std::remove_cvref_t<S>, variant_child> && !std::same_as<std::remove_cvref_t<S>, flat_variant<Ms...>>
                 && (AssignableFrom<built_t<Ms, C>, S> || ...))
    variant_child& operator=(const S& source)
    {
        constexpr auto at = boost::mp11::mp_find_if_q<boost::mp11::mp_list<built_t<Ms, C>...>, takes<S>>::value;
        if (this->index() != at)
            this->template emplace<at>();
        std::get<at>(*this) = source;
        return *this;
    }

    /// From a variant of what its alternatives take (a std::variant of views or keys, another flat_variant): the
    /// alternative it holds, as one source.
    template<typename S>
        requires(!std::same_as<std::remove_cvref_t<S>, variant_child> && !std::same_as<std::remove_cvref_t<S>, flat_variant<Ms...>> && variant_value<S>
                 && !(AssignableFrom<built_t<Ms, C>, S> || ...))
    variant_child& operator=(const S& source)
    {
        visit([&](const auto& alternative) { *this = alternative; }, source);
        return *this;
    }
};

/// A variant_child resolved through a context (a builder's member) as the std::variant of its alternatives' built forms.
template<typename C, typename... Ms>
struct resolution<variant_child<C, Ms...>> : detail::variant_resolution<std::variant, built_t<Ms, C>...>
{
};

namespace detail
{
template<typename B, typename T>
inline constexpr bool child_of_kind = false;
template<typename U, typename C, typename K, typename T>
inline constexpr bool child_of_kind<child<U, C, K>, T> = std::same_as<U, T>;

/// Whether a variant member's alternative M is built as a child of kind T.
template<typename T, typename C>
struct builds_child_of
{
    template<typename M>
    using fn = std::bool_constant<child_of_kind<built_t<M, C>, T>>;
};
}  // namespace detail

/// The builder of the alternative of kind T a variant member holds, to fill: the one it holds where it holds T built,
/// else, the member switched to that alternative, one from `source` (as builder_of a child takes it: a maker, a pool,
/// or a storage that checks out builders of T).
template<typename T, typename C, typename... Ms, typename Source>
builder<T, C>& builder_of(variant_child<C, Ms...>& held, Source&& source)
{
    constexpr auto at = boost::mp11::mp_find_if_q<boost::mp11::mp_list<Ms...>, detail::builds_child_of<T, C>>::value;
    static_assert(at < sizeof...(Ms), "urd::builder_of: no alternative of the variant member is a child of kind T.");
    if (held.index() != at)
        held.template emplace<at>();
    return urd::builder_of(std::get<at>(held), std::forward<Source>(source));
}

/// The context a child of key K is built in, held by a builder read through C: the context of the view C makes of K (its
/// record's owner: C itself, or a repository C nests, as the key's view is read), C where C makes no view of K. So a
/// child's builder is read through the context its record is, as its view is.
template<typename K, typename C>
struct child_context
{
    using type = C;
};

template<typename K, typename C>
    requires ViewsKeys<C, K>
struct child_context<K, C>
{
    using type = view_context_t<decltype(std::declval<const C&>().view(std::declval<K>()))>;
};

template<typename K, typename C>
using child_context_t = typename child_context<K, C>::type;

/// The context a builder of record T is read through, reached from context C: the context a child of T's key is built
/// in (child_context: its owner, C itself or a repository C nests); C for a record of no key of its own (one held in
/// place).
template<typename T, typename C>
struct record_context
{
    using type = C;
};

template<typename T, typename C>
    requires stored_record<T>
struct record_context<T, C>
{
    using type = child_context_t<key_t<T>, C>;
};

template<typename T, typename C>
using record_context_t = typename record_context<T, C>::type;

/// A stored record's key (its index, or a key of its own several parts: urd::key_of) is built as a child of the record,
/// in the context the record is read through (child_context).
template<typename... Ks, typename C>
    requires stored_record<typename key<Ks...>::element_type> && std::same_as<key_t<typename key<Ks...>::element_type>, key<Ks...>>
struct built_form<key<Ks...>, C>
{
    using type = child<typename key<Ks...>::element_type, child_context_t<key<Ks...>, C>, key<Ks...>>;

    static void assign(key<Ks...> value, type& into) { into.template emplace<key<Ks...>>(value); }
};

template<typename T, typename C>
    requires(!PlainValue<T>)
struct built_form<data<T>, C>
{
    using type = builder<T, C>;

    /// Its index as it is, each field from the record's of the same position (a builder's fields are its record's).
    static void assign(const data<T>& value, type& into)
        requires(detail::fields_made_from_record<T, C>())
    {
        if constexpr (SelfIndexed<T>)
            into.index = value.index;
        [&]<typename... Ds, typename... Bs>(Fields<Ds...> /*record*/, Fields<Bs...> /*builder*/)
        { (built_form<member_type_t<Ds::member>, C>::assign(value.*Ds::member, into.*Bs::member), ...); }(data<T>::fields(), type::fields());
    }
};

/// Fills the builder `into` from the record `value` (each field from the record's of the same position): a builder
/// takes no assignment of its own (its type is a record's), so a nested builder is filled through this.
template<typename T, typename C>
    requires(!PlainValue<T> && detail::fields_made_from_record<T, C>())
void fill(builder<T, C>& into, const data<T>& value)
{ built_form<data<T>, C>::assign(value, into); }

template<typename M, typename C>
struct built_form<flat_vector<M>, C>
{
    using type = children<M, C>;

    static void assign(const flat_vector<M>& value, type& into)
        requires made_from_record<M, C>
    {
        into.resize(value.size());
        for (std::size_t i = 0; i < value.size(); ++i)
            built_form<M, C>::assign(value[i], into[i]);
    }
};

template<typename M, typename C>
struct built_form<flat_optional<M>, C>
{
    using type = optional_child<M, C>;

    static void assign(const flat_optional<M>& value, type& into)
        requires made_from_record<M, C>
    {
        if (!value.has_value())
        {
            into.reset();
            return;
        }
        if (!into.has_value())
            into.emplace();
        built_form<M, C>::assign(*value, *into);
    }
};

template<typename M, typename N, typename C>
struct built_form<flat_pair<M, N>, C>
{
    using type = std::pair<built_t<M, C>, built_t<N, C>>;

    static void assign(const flat_pair<M, N>& value, type& into)
        requires made_from_record<M, C> && made_from_record<N, C>
    {
        built_form<M, C>::assign(value.first, into.first);
        built_form<N, C>::assign(value.second, into.second);
    }
};

template<typename... Ms, typename C>
struct built_form<flat_variant<Ms...>, C>
{
    using type = variant_child<C, Ms...>;

    /// Its alternative's form, at the alternative's position (kept where it holds that alternative already).
    static void assign(const flat_variant<Ms...>& value, type& into)
        requires(made_from_record<Ms, C> && ...)
    {
        value.apply(
            [&]<typename A>(const A& alternative)
            {
                constexpr auto at = boost::mp11::mp_find<boost::mp11::mp_list<Ms...>, A>::value;
                if (into.index() != at)
                    into.template emplace<at>();
                built_form<A, C>::assign(alternative, std::get<at>(into));
            });
    }
};

/// The index an insert gives: of the pair (view or index, created) a repository's insert returns, of the interned
/// record's view (an index_view: its key), or the index itself.
template<typename U>
key<U> inserted_index(key<U> at) noexcept
{ return at; }

template<typename T, typename C, typename K>
K inserted_index(const index_view<T, C, K>& view) noexcept
{ return view.index(); }

/// An insert's result (std::set's convention): the interned record, as its view or its index (the overloads above),
/// and whether it was created.
template<typename A>
auto inserted_index(const std::pair<A, bool>& inserted) noexcept
{ return urd::inserted_index(inserted.first); }

/// What a key function gives for a child whose record it did not find (a lookup that interns nothing): its key is none.
struct missing_key
{
};

namespace detail
{
/// A slot of type S that is a child: an index of a type in the list Types.
template<typename S, typename Types>
concept child_of = Key<std::remove_const_t<S>> && boost::mp11::mp_contains<Types, typename std::remove_const_t<S>::element_type>::value;

/// walk over record's members, but for its own handle: a direct member of type key<T>.
template<typename T, typename R, typename F>
void walk_members(R& record, F f)
{
    for_each_cista_member(record,
                          [&]<typename M>(M& member)
                          {
                              if constexpr (!std::same_as<std::remove_const_t<M>, key<T>>)
                                  walk(member, f);
                          });
}

/// Assigns source's members to scratch's, all but scratch's own handle (a direct member of type key<T>, which stays as
/// it is: none in a checked-out scratch), each written in place (detail::assign_value: a flat vector keeps the memory
/// it has, so a scratch reused across calls allocates only where a member grows beyond what it held before).
template<typename T, typename R>
void assign_members(R& scratch, const R& source)
{
    [&]<auto... Ms>(Members<Ms...>)
    {
        (
            [&]
            {
                if constexpr (!std::same_as<std::remove_cvref_t<decltype(scratch.*Ms)>, key<T>>)
                    detail::assign_value(source.*Ms, scratch.*Ms);
            }(),
            ...);
    }(R::cista_members());
}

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

/// What a child's form holds, as a key function takes it: its key (interned), its builder (built: read), or its record
/// not interned yet (held: writable, interning may prepare it).
template<Key K>
const K& form_of(const K& interned) noexcept
{ return interned; }  // NOLINT(bugprone-return-const-ref-from-parameter): called with a child's form held, never a temporary

template<typename U, typename C>
const builder<U, C>& form_of(const handle<builder<U, C>>& built) noexcept
{ return *built; }

/// A built child of a source written into (insert and find write a child's key and its other fields back into it).
template<typename U, typename C>
builder<U, C>& form_of(handle<builder<U, C>>& built) noexcept
{ return *built; }

template<typename U>
data<U>& form_of(const handle<data<U>>& held) noexcept
{ return *held; }

/// Whether a record's member of type M takes a built value of another type B as it is (a library's own built form that
/// assigns itself into its record's form).
template<typename M, typename B>
concept AssignsBuilt = !std::same_as<M, B> && requires(M& target, const B& source) { target = source; };

}  // namespace detail

/// A builder B of a record of U, read (const) or written into (its children given back their keys): the source of
/// map_children. One template over the source's constness: a child's form is handed to f as the source holds it.
template<typename B, typename U>
concept BuilderOf = Builder<std::remove_const_t<B>> && std::same_as<kind_of_t<std::remove_const_t<B>>, U>;

namespace detail
{

template<typename U, typename B, typename F>
void assign_built(data<U>& target, B& source, F& f);

/// A variant member: the alternative it holds, at the same position.
template<typename... Ms, typename B, typename F>
void assign_alternative(flat_variant<Ms...>& target, B& source, F& f);

/// A builder's member written into its record's member of the same position, converted: a child (urd::child) as the key
/// f gives for the form it holds, a builder held in place as its record (or, where its record holds the key of a record
/// stored in a pool of its own, as the key f gives for it), std's containers (and a Store of children, in its order) as
/// the flat ones, a built value its record's member takes by assignment (AssignsBuilt) so, a value as it is. The source
/// B is read (const) or written into: its children's forms go to f as the source holds them (a built child writable
/// where the source is), so that an insert or a lookup gives each built child its key back.
template<typename M, typename B, typename F>
void assign_member(M& target, B& source, F& f)
{
    using Source = std::remove_const_t<B>;
    if constexpr (std::same_as<M, Source>)
        detail::assign_value(std::as_const(source), target);
    else if constexpr (Child<Source>)
        std::visit([&](auto& form) { target = detail::as_key<M>(f(detail::form_of(form))); }, source);
    else if constexpr (Record<M> && Builder<Source>)
        detail::assign_built(target, source, f);
    else if constexpr (Key<M> && Builder<Source>)
        target = detail::as_key<M>(f(source));
    else if constexpr (FlatVector<M> && (StdVector<Source> || is_store<Source>) )
    {
        using size_type = typename M::size_type;
        target.resize(static_cast<size_type>(source.size()));
        auto at = size_type { 0 };
        for (auto& element : source)
            detail::assign_member(target[at++], element, f);
    }
    else if constexpr (FlatOptional<M> && StdOptional<Source>)
    {
        if (!source.has_value())
            target.reset();
        else
        {
            auto value = std::remove_cvref_t<decltype(*target)>();
            detail::assign_member(value, *source, f);
            target = std::move(value);
        }
    }
    else if constexpr (FlatPair<M> && pair_value<Source>)
    {
        detail::assign_member(target.first, source.first, f);
        detail::assign_member(target.second, source.second, f);
    }
    else if constexpr (FlatVariant<M> && StdVariant<Source>)
        detail::assign_alternative(target, source, f);
    else if constexpr (AssignsBuilt<M, Source>)
        target = std::as_const(source);
    else
        static_assert(false, "urd::map_children: a builder's member is written into its record's member");
}

/// The alternative at I of a variant member, which the source holds.
template<std::size_t I, typename... Ms, typename B, typename F>
void assign_alternative_at(flat_variant<Ms...>& target, B& source, F& f)
{
    auto value = std::variant_alternative_t<I, std::variant<Ms...>>();
    detail::assign_member(value, std::get<I>(source), f);
    target = std::move(value);
}

template<typename... Ms, typename B, typename F>
void assign_alternative(flat_variant<Ms...>& target, B& source, F& f)
{
    constexpr auto alternatives = std::variant_size_v<std::remove_const_t<B>>;
    static_assert(sizeof...(Ms) == alternatives, "urd::map_children: a builder's variant member has its record's alternatives");
    // One fold over the alternatives (not a recursion through them): the instantiation depth does not grow with their
    // number.
    [&]<std::size_t... I>(std::index_sequence<I...> /*alternatives*/)
    {
        static_cast<void>(((source.index() == I && (detail::assign_alternative_at<I>(target, source, f), true)) || ...));
    }(std::make_index_sequence<alternatives> {});
}

/// A builder's fields written into its record's, in step (the same names, in the same order).
template<typename... Ds, typename... Bs, typename D, typename B, typename F>
void assign_fields(Fields<Ds...> /*record*/, Fields<Bs...> /*built*/, D& target, B& source, F& f)
{
    static_assert(sizeof...(Ds) == sizeof...(Bs), "urd::map_children: a builder has its record's fields");
    static_assert(((Ds::name == Bs::name) && ...), "urd::map_children: a builder's fields are its record's, in order");
    (detail::assign_member(target.*Ds::member, source.*Bs::member, f), ...);
}

template<typename U, typename B, typename F>
void assign_built(data<U>& target, B& source, F& f)
{ detail::assign_fields(data<U>::fields(), std::remove_const_t<B>::fields(), target, source, f); }

/// Whether members M and N are the same member (of the same type, the same pointer).
template<auto M, auto N>
consteval bool same_member() noexcept
{
    if constexpr (std::same_as<decltype(M), decltype(N)>)
        return M == N;
    else
        return false;
}

/// Whether member M is one of the members Ms.
template<auto M, auto... Ms>
consteval bool is_member_of(Members<Ms...> /*members*/) noexcept
{ return (detail::same_member<M, Ms>() || ...); }

/// Whether every member Ms is the member of one of the fields Fs.
template<auto... Ms, typename... Fs>
consteval bool members_are_fields(Members<Ms...> /*members*/, Fields<Fs...> /*fields*/) noexcept
{ return (detail::is_member_of<Ms>(Members<Fs::member...> {}) && ...); }

/// Whether member M is one a lookup of a record D writes: one that identifies it (identifying_members_of) or one the
/// known parts of its key are read from (key_members_of).
template<typename D, auto M>
consteval bool is_lookup_member() noexcept
{ return detail::is_member_of<M>(urd::identifying_members_of<D>()) || detail::is_member_of<M>(urd::key_members_of<D>()); }

/// Whether one of the members Ms is of type K.
template<typename K, auto... Ms>
consteval bool has_member_of_type(Members<Ms...> /*members*/) noexcept
{ return (std::same_as<std::remove_cv_t<member_type_t<Ms>>, K> || ...); }

/// Whether the known parts Ps of a key (all but its last, which the store writes: none for a key of one part) are each
/// held by a member a lookup of D writes: one of type key<P> among its identifying or key members.
template<typename D, typename... Ps>
consteval bool holds_known_parts(boost::mp11::mp_list<Ps...> /*known*/) noexcept
{ return ((detail::has_member_of_type<key<Ps>>(urd::identifying_members_of<D>()) || detail::has_member_of_type<key<Ps>>(urd::key_members_of<D>())) && ...); }

/// The known parts of T's key: all but the last.
template<typename T>
using known_parts_of = boost::mp11::mp_pop_back<boost::mp11::mp_rename<key_t<T>, boost::mp11::mp_list>>;

/// A builder's fields that a lookup writes (is_lookup_member) written into its record's, in step (assign_fields); the
/// others emptied (empty_member: their buffers kept), so that the scratch record holds nothing of an earlier one.
template<typename... Ds, typename... Bs, typename D, typename B, typename F>
void assign_lookup_fields(Fields<Ds...> /*record*/, Fields<Bs...> /*built*/, D& target, B& source, F& f)
{
    static_assert(sizeof...(Ds) == sizeof...(Bs), "urd::map_lookup_children: a builder has its record's fields");
    static_assert(((Ds::name == Bs::name) && ...), "urd::map_lookup_children: a builder's fields are its record's, in order");
    (
        [&]
        {
            if constexpr (detail::is_lookup_member<D, Ds::member>())
                detail::assign_member(target.*Ds::member, source.*Bs::member, f);
            else
                detail::empty_member(target.*Ds::member);
        }(),
        ...);
}
}  // namespace detail

/// Whether a record of T is looked up by some of its fields: those that identify it and those the known parts of its
/// key are read from (key_members_of), each a field's member; together they hold every known part of its key (a member
/// of type key<P> for each part P but the last). What a lookup writes of a builder (map_lookup_children) and leaves to
/// read back into it (build_non_lookup_from). The key's known parts are checked by their types: which member key()
/// reads is its body's, so a key read from a member of another kind, or a part read from a member that is not declared
/// while another of its type is, is not caught.
template<typename T>
concept LookedUpByFields =
    HasFields<data<T>> && Identifiable<data<T>> && detail::members_are_fields(urd::identifying_members_of<data<T>>(), data<T>::fields())
    && detail::members_are_fields(urd::key_members_of<data<T>>(), data<T>::fields()) && detail::holds_known_parts<data<T>>(detail::known_parts_of<T> {});

namespace detail
{
/// f(context.view(child)) for each child of the field Member of a record in its stored form S (urd::stored_field: in
/// place for a record held whole, by value from a record laid out by its store): its children of Types, or, for a
/// member whose elements are children by their position (element_children), each element that is one where the context
/// resolves its kind.
template<typename Types, auto Member, typename S, typename C, typename F>
void visit_field_children(const S& stored, const C& context, F& f)
{
    decltype(auto) member = stored_field<Member, S>::read(stored);
    if constexpr (HasElementChildren<Member>)
    {
        using Children = element_children<Member>;
        if constexpr (ViewsKeys<C, typename Children::child_type>)
        {
            auto position = std::size_t { 0 };
            for (const auto element : member)
            {
                if (Children::is_child(stored, context, position))
                    f(context.view(Children::child(element)));
                ++position;
            }
        }
        else
            return;  // a context that resolves no child of the kind names none
    }
    else
    {
        auto visit = [&]<typename X>(X& child)
            requires detail::child_of<std::remove_const_t<X>, Types> { f(context.view(child)); };
        detail::walk(member, visit);
    }
}

/// The field Member of scratch, its children replaced by what f(context.view(child)) reads (urd::store); an element
/// that is a child by its position (element_children) by the key f gives for its view.
template<typename Types, auto Member, typename R, typename S, typename C, typename F>
void map_field_children(R& scratch, const S& source, const C& context, F& f)
{
    auto& member = scratch.*Member;
    if constexpr (HasElementChildren<Member>)
    {
        using Children = element_children<Member>;
        using Child = typename Children::child_type;
        if constexpr (ViewsKeys<C, Child>)
        {
            for (std::size_t position = 0; position < member.size(); ++position)
                if (Children::is_child(source, context, position))
                    member[position] = Children::element(resolution<Child>::stored(f(context.view(Children::child(member[position])))));
        }
        else
            return;  // a context that resolves no child of the kind names none
    }
    else
    {
        auto replace = [&]<typename X>(X& child)
            requires detail::child_of<X, Types> { urd::store(child, f(context.view(child))); };
        detail::walk(member, replace);
    }
}

/// scratch's fields from a record of T in its stored form S (urd::stored_field), all but its own handle, each written
/// in place (detail::assign_value), so a scratch reused across calls allocates only where a field grows.
template<typename T, typename R, typename S>
void assign_fields_from(R& scratch, const S& source)
{
    [&]<typename... Ds>(Fields<Ds...> /*record*/)
    {
        (
            [&]
            {
                decltype(auto) value = stored_field<Ds::member, S>::read(source);
                auto& target = scratch.*Ds::member;
                if constexpr (std::same_as<std::remove_cvref_t<decltype(value)>, std::remove_cvref_t<decltype(target)>>)
                    detail::assign_value(value, target);
                else if constexpr (FlatVector<std::remove_cvref_t<decltype(target)>>)
                    target.set(std::ranges::begin(value), std::ranges::end(value));  // a range read out of a record laid out by its store
                else
                    target = value;
            }(),
            ...);
    }(data<T>::fields());
}
}  // namespace detail

/// Calls f(context.view(child)) for every child of a record of T (in any stored form: data<T>, its stored_ref), field by
/// field in order: its children of Types, and the elements of a member that are children by their position.
template<typename Types, typename T, typename R, typename C, typename F>
void for_each_child(const R& record, const C& context, F f)
{
    if constexpr (RecordFields<T>)
        [&]<typename... Ds>(Fields<Ds...> /*record*/) { (detail::visit_field_children<Types, Ds::member>(record, context, f), ...); }(data<T>::fields());
    else
        detail::walk_members<T>(record,
                                [&]<typename S>(S& child)
                                    requires detail::child_of<S, Types> { f(context.view(child)); });  // a plain value of its own: its members
}

/// for_each_child of the record a view reads, in its stored form, through its own context: the way to visit a view's
/// children without handing its stored form out of urd (detail::view_access).
template<typename Types, typename T, typename V, typename F>
void for_each_child(const V& source, F f)
{ urd::for_each_child<Types, T>(detail::view_access::stored(source), source.context(), std::move(f)); }

/// source (a record of T in any stored form) with every child c replaced by what f(context.view(c)) reads, stored as c
/// (urd::store), field by field, written into scratch, which it returns: f returns an index of c's type, or a view of
/// one; an element of a member that is a child by its position likewise. source is read, not copied (a record is
/// move-only): scratch's fields are assigned from it (detail::assign_fields_from), so a scratch reused across calls (a
/// checked-out builder) allocates nothing once its members have grown; scratch's own handle stays as it is.
template<typename Types, typename T, typename S, typename R, typename C, typename F>
R& map_children(const S& source, R& scratch, const C& context, F f)
{
    if constexpr (RecordFields<T>)
    {
        detail::assign_fields_from<T>(scratch, source);
        [&]<typename... Ds>(Fields<Ds...> /*record*/) { (detail::map_field_children<Types, Ds::member>(scratch, source, context, f), ...); }(data<T>::fields());
    }
    else
    {
        // a plain value of its own (no record): its members, as they are held
        detail::assign_members<T>(scratch, source);
        detail::walk_members<T>(scratch,
                                [&]<typename X>(X& child)
                                    requires detail::child_of<X, Types> { urd::store(child, f(context.view(child))); });
    }
    return scratch;
}

/// The record of a builder, written into scratch (a reused record: its buffers kept, its own handle as it is): each
/// field in step with the builder's (urd::builder: the same names, in the same order), each child (urd::child: interned,
/// built, or a record not interned yet; a vector's elements one by one, each in its own form) replaced by the key f
/// gives for it in its form: f(key) for an interned one, f(const builder&) for a built one, f(data&) for a
/// record not interned yet; f returns a key, a view of one, the pair a repository's insert returns, or missing_key.
/// Builders held in place are written as their records, std's containers as the flat ones.
template<typename T, BuilderOf<T> B, typename F>
data<T>& map_children(B& source, data<T>& scratch, F f)
{
    detail::assign_built(scratch, source, f);
    return scratch;
}

/// map_children of the fields a lookup writes (LookedUpByFields: those that identify the record and those the known
/// parts of its key are read from), each child replaced by the key f gives for it, the other fields of scratch emptied:
/// what a lookup by identity writes (a child of a field that does not identify the record is not looked up).
template<LookedUpByFields T, BuilderOf<T> B, typename F>
data<T>& map_lookup_children(B& source, data<T>& scratch, F f)
{
    detail::assign_lookup_fields(data<T>::fields(), std::remove_const_t<B>::fields(), scratch, source, f);
    return scratch;
}

/// The parts Ps of its key a record is known by before it is stored (its key(), all but the last part, which its store
/// writes): what it is inserted under. None for a key of one part.
template<typename... Ps, typename T>
key<Ps...> built_key(const data<T>& record)
{
    if constexpr (sizeof...(Ps) == 0)
        return key<>();
    else
    {
        const auto whole = record.key();
        return key<Ps...>(whole.template get<Ps>()...);
    }
}

/// Interns a builder: its record written into scratch (map_children), each child as the key `insert` gives it, then the
/// record inserted. `insert` takes every form a child holds: an interned child's key (kept as it is), a built one's builder (interned again, with a scratch
/// record of its own) and a record not interned yet, of every kind the builder holds, and inserts it into the repository that holds its kind; so built children
/// first. A child of a kind another context holds must be interned there: insert takes only its key (a built one or a record of that kind does not compile).
/// Returns what insert(scratch) returns.
template<typename T, BuilderOf<T> B, typename Insert>
decltype(auto) insert(B& built, data<T>& scratch, Insert insert)
{
    urd::map_children(built, scratch, [&](auto& form) -> decltype(auto) { return insert(form); });
    return insert(scratch);
}

namespace detail
{
/// Whether a builder holds a member of type K as its record does although it names a record (a key of its own, as a
/// row's: it resolves through context Cx to a view with a key, urd::Indexed): build_from builds it as a child.
template<typename K, typename Cx>
concept held_key = requires(const K& key, const Cx& context) {
    { urd::resolve(key, context) } -> Indexed;
};

template<typename U, typename C, typename D, typename Cx, typename F>
    requires(!Builder<D>)
void build_fields_of(builder<U, C>& target, const D& source, const Cx& context, F& f);
template<typename U, typename C, typename D, typename Cx, typename F>
void build_fields_of(builder<U, C>& target, const builder<U, D>& source, const Cx& context, F& f);

/// A variant member: the alternative its record's holds, at the same position.
template<typename... Bs, typename... Ms, typename Cx, typename F>
void build_alternative(std::variant<Bs...>& target, const flat_variant<Ms...>& source, const Cx& context, F& f);

/// A builder's member from its record's (or another builder's of the same record), read through `context`
/// (build_from):
/// - a child from a record's key: the key of the view f gives for the element it names (f(view): as it is, or the view
///   in another repository that copying gives), none as the empty child; from a view that has the key already: its key;
///   from another builder's child: its key where it is interned (a built or held child is owned by its builder, not
///   copied: std::bad_variant_access);
/// - a builder held in place from its record, or from another builder of the record; from its record's key, as the
///   context reads that record into it (UnpacksBuilt: a record whose stored form lies in a pool of its own);
/// - std's containers from the flat ones (or from std's of the record's form), element by element;
/// - a key held as it is (held_key): the key of the view f gives for what it names, none as it is;
/// - a value from a readout of another type (a stored form's field read as a view over its storage): as the built
///   value's type writes it (urd::store); anything else as it is.
template<typename T, typename R, typename Cx, typename F>
void build_member(T& target, const R& source, const Cx& context, F& f)
{
    if constexpr (Child<T>)
    {
        using K = std::variant_alternative_t<0, T>;
        if constexpr (std::same_as<R, T>)
            detail::build_member(target, std::get<K>(source), context, f);
        else if constexpr (std::same_as<R, K>)
        {
            if (source == K {})
                target = T {};
            else
                urd::store(target, f(context.view(source)));
        }
        else if constexpr (IndexedBy<R, K>)
            target.template emplace<K>(source.index());
        else
            static_assert(false, "urd::build_from: a child is built from its key, a view of its record, or another builder's child");
    }
    else if constexpr (Builder<T> && Key<R> && UnpacksBuilt<Cx, R, T>)
        context.unpack_built(source, target);
    else if constexpr (Builder<T> && Key<R> && ViewsKeys<Cx, R>)
    {
        // A builder held in place for the key of an interned record: built from that record, read through the context
        // that holds it (the key's view's), as the view reads it.
        const auto view = context.view(source);
        detail::build_fields_of(target, urd::record_at(view.context(), view.index()), view.context(), f);
    }
    else if constexpr (Builder<T>)
        detail::build_fields_of(target, source, context, f);
    else if constexpr (StdVector<T> && (FlatVector<R> || StdVector<R>) )
    {
        target.resize(source.size());
        for (std::size_t i = 0; i < target.size(); ++i)
            detail::build_member(target[i], source[static_cast<typename R::size_type>(i)], context, f);
    }
    else if constexpr (StdOptional<T> && optional_value<R>)
    {
        if (!source.has_value())
            target.reset();
        else
        {
            target.emplace();
            detail::build_member(*target, *source, context, f);
        }
    }
    else if constexpr (pair_value<T> && FlatPair<R>)
    {
        detail::build_member(target.first, source.first, context, f);
        detail::build_member(target.second, source.second, context, f);
    }
    else if constexpr (StdVariant<T> && FlatVariant<R>)
        detail::build_alternative(target, source, context, f);
    else if constexpr (std::same_as<T, R>)
    {
        if constexpr (held_key<T, Cx>)
        {
            if (source == T {})
                target = source;
            else
                urd::store(target, f(urd::resolve(source, context)));
        }
        else
            detail::assign_value(source, target);
    }
    else if constexpr (stores<T, R>)
        urd::store(target, source);
    else
        static_assert(false, "urd::build_from: a builder's member is built from its record's member");
}

/// The alternative at I of a builder's variant member, built from the record's, which holds it.
template<std::size_t I, typename... Bs, typename... Ms, typename Cx, typename F>
void build_alternative_at(std::variant<Bs...>& target, const flat_variant<Ms...>& source, const Cx& context, F& f)
{
    auto& alternative = target.template emplace<I>();
    detail::build_member(alternative, cista::get<I>(source), context, f);
}

template<typename... Bs, typename... Ms, typename Cx, typename F>
void build_alternative(std::variant<Bs...>& target, const flat_variant<Ms...>& source, const Cx& context, F& f)
{
    static_assert(sizeof...(Bs) == sizeof...(Ms), "urd::build_from: a builder's variant member has its record's alternatives");
    // One fold over the alternatives (not a recursion through them): the instantiation depth does not grow with their
    // number.
    [&]<std::size_t... I>(std::index_sequence<I...> /*alternatives*/)
    {
        static_cast<void>(((source.index() == I && (detail::build_alternative_at<I>(target, source, context, f), true)) || ...));
    }(std::make_index_sequence<sizeof...(Ms)> {});
}

/// A builder's member from a record's member Member, read through the source's member SourceMember of its form D
/// (urd::stored_field: in place for a record held whole or a builder, by value from a record laid out by its store;
/// a builder's member is the record's of the same position): a member whose elements are children
/// or plain values by their position (HasElementChildren) element by element, a child as f gives for its view, a plain
/// value as it is; any other member as build_member builds it.
template<auto Member, auto SourceMember, typename BM, typename D, typename Cx, typename F>
void build_field(BM& target, const D& source, const Cx& context, F& f)
{
    decltype(auto) member = stored_field<SourceMember, D>::read(source);
    if constexpr (HasElementChildren<Member>)
    {
        using Children = element_children<Member>;
        using Child = typename Children::child_type;
        target.clear();
        auto position = std::size_t { 0 };
        for (const auto element : member)
        {
            if constexpr (ViewsKeys<Cx, Child>)
            {
                if (Children::is_child(source, context, position))
                    target.push_back(Children::element(resolution<Child>::stored(f(context.view(Children::child(element))))));
                else
                    target.push_back(element);
            }
            else
                target.push_back(element);  // a context that resolves no child of the kind names none: every element is plain
            ++position;
        }
    }
    else
        detail::build_member(target, member, context, f);
}

template<typename... Bs, typename... Ds, typename... Ss, typename B, typename D, typename Cx, typename F>
void build_fields(Fields<Bs...> /*built*/, Fields<Ds...> /*record*/, Fields<Ss...> /*source*/, B& target, const D& source, const Cx& context, F& f)
{
    static_assert(sizeof...(Bs) == sizeof...(Ds) && sizeof...(Ss) == sizeof...(Ds), "urd::build_from: a builder has its record's fields");
    static_assert(((Bs::name == Ds::name) && ...) && ((Ss::name == Ds::name) && ...), "urd::build_from: a builder's fields are its record's, in order");
    (detail::build_field<Ds::member, Ss::member>(target.*Bs::member, source, context, f), ...);
}

/// A builder's fields from a record of U in any stored form (data<U>, its stored_ref: a record_ref or a reader of a
/// record laid out by its store).
template<typename U, typename C, typename D, typename Cx, typename F>
    requires(!Builder<D>)
void build_fields_of(builder<U, C>& target, const D& source, const Cx& context, F& f)
{ detail::build_fields(builder<U, C>::fields(), data<U>::fields(), data<U>::fields(), target, source, context, f); }

/// A builder's fields from another builder's of the same record (of any context: a builder read through its view, as
/// copying it into another repository does).
template<typename U, typename C, typename D, typename Cx, typename F>
void build_fields_of(builder<U, C>& target, const builder<U, D>& source, const Cx& context, F& f)
{ detail::build_fields(builder<U, C>::fields(), data<U>::fields(), builder<U, D>::fields(), target, source, context, f); }

/// A builder's fields that a lookup does not write (is_lookup_member) built from the record's (build_fields), the others
/// left as they are.
template<typename... Bs, typename... Ds, typename B, typename D, typename Cx, typename F>
void build_non_lookup_fields(Fields<Bs...> /*built*/, Fields<Ds...> /*record*/, B& target, const D& source, const Cx& context, F& f)
{
    static_assert(sizeof...(Bs) == sizeof...(Ds), "urd::build_non_lookup_from: a builder has its record's fields");
    static_assert(((Bs::name == Ds::name) && ...), "urd::build_non_lookup_from: a builder's fields are its record's, in order");
    using T = kind_of_t<B>;
    (
        [&]
        {
            if constexpr (!detail::is_lookup_member<data<T>, Ds::member>())
                detail::build_field<Ds::member, Ds::member>(target.*Bs::member, source, context, f);
        }(),
        ...);
}

/// Whether a builder B holds its own key in its member `index`: the last part of its record's key (a row's within its
/// relation, a numbered kind's whole key).
template<typename B>
concept HoldsOwnKey = HoldsIndex<B> && std::same_as<std::remove_cvref_t<decltype(std::declval<const B&>().index)>, key<kind_of_t<B>>>;
}  // namespace detail

/// A builder's member from its record's, read through `context`: each child as the view the context gives for it, a
/// record held in place as its builder, the flat containers as std's (a term written by a function that gives a
/// record's, say).
template<typename B, typename M, typename Cx>
void build_member(B& target, const M& source, const Cx& context)
{
    const auto as_it_is = [](const auto& view) { return view; };
    detail::build_member(target, source, context, as_it_is);
}

/// A child written from a reading of its kind, as build_member copies a child from another builder's: the key of the
/// record it reads where that is interned (interned_view; a built or held one is its holder's, not copied).
template<typename U, typename C, typename K, typename R>
void copy_child(child<U, C, K>& target, const R& reading)
{ target.template emplace<K>(urd::interned_view(reading).index()); }

namespace detail
{
[[noreturn]] inline missing_key child_not_interned() { throw std::invalid_argument("urd::child_record: a built child's own children are interned first"); }
}  // namespace detail

/// The record of a child not interned yet, as another repository interns it (writable: an insert prepares it in place):
/// a held one's own; a built one's written into scratch (map_children), its own children interned already, kept as
/// their keys (one that is not throws std::invalid_argument). An interned child has its key instead
/// (std::bad_variant_access).
template<typename T, typename C, typename K>
data<T>& child_record(child<T, C, K>& held, data<T>& scratch)
{
    if (const auto* record = std::get_if<held_child<T, C>>(&held))
        return **record;
    return urd::map_children(urd::built(held),
                             scratch,
                             []<typename Form>(Form& form)
                             {
                                 using Plain = std::remove_const_t<Form>;
                                 if constexpr (Builder<Plain> || Record<Plain>)
                                     return detail::child_not_interned();
                                 else
                                     return Plain(form);
                             });
}

/// Whether a reading of a T (a view of it, or a resolved child: the variant of the views of its forms) reads the
/// interned record `interned` (the same context, the same key): a built or held record is another record, even of the
/// same values.
template<typename R, typename T, typename C, typename K>
bool is_interned_as(const R& reading, const index_view<T, C, K>& interned)
{
    return urd::visit_view(reading,
                           [&interned](const auto& view)
                           {
                               if constexpr (std::same_as<std::remove_cvref_t<decltype(view)>, index_view<T, C, K>>)
                                   return &view.context() == &interned.context() && view.index() == interned.index();
                               else
                                   return false;
                           });
}

/// A builder filled from the record a view reads, through the view's own context: each field in step with the record's
/// (urd::builder: the same names, in the same order), each child (a child member, or a key held as it is:
/// held_key) as the view f gives for the view of the element it names (f(view of the child): a view in the builder's context, as copying into another
/// repository gives it). The mirror of map_children(builder, scratch, f); target's buffers are reused, its own index stays.
template<typename V, typename T, typename C, typename F>
builder<T, C>& build_from(const V& source, builder<T, C>& target, F f)
{
    detail::build_fields_of(target, detail::view_access::stored(source), source.context(), f);
    return target;
}

/// build_from with each child as the view it names: a builder filled from a record of its own repository, or from
/// another builder of it (its buffers reused, its own index kept).
template<typename V, typename T, typename C>
builder<T, C>& build_from(const V& source, builder<T, C>& target)
{
    return urd::build_from(source, target, [](const auto& view) { return view; });
}

/// A builder given the key of the record an interned view reads (the record it was stored as), where it holds its own
/// (detail::HoldsOwnKey: the last part of the view's key); else left as it is.
template<Indexed V, typename T, typename C>
builder<T, C>& build_key_from(const V& source, builder<T, C>& target)
{
    if constexpr (detail::HoldsOwnKey<builder<T, C>>)
        target.index = source.index().template get<T>();
    return target;
}

/// A builder made the stored record that an interned view reads, which it is identified with (a lookup by identity
/// found it, or an insert found it stored already): its fields a lookup does not write (LookedUpByFields: those that
/// neither identify the record nor hold its key's known parts) built from the record's through the view's context (as
/// build_from builds them: a builder held in place read from its record's key, UnpacksBuilt), the fields a lookup
/// writes left as they are (they equal the record's), and its own key the view's (build_key_from).
template<Indexed V, LookedUpByFields T, typename C>
builder<T, C>& build_non_lookup_from(const V& source, builder<T, C>& target)
{
    const auto as_it_is = [](const auto& view) { return view; };
    detail::build_non_lookup_fields(builder<T, C>::fields(), data<T>::fields(), target, detail::view_access::stored(source), source.context(), as_it_is);
    return urd::build_key_from(source, target);
}

/// map_children of the record a view reads, through its own context: the way to rebuild a record from a view without
/// handing its stored form out of urd (detail::view_access).
template<typename Types, typename T, typename V, typename R, typename F>
R& map_children(const V& source, R& scratch, F f)
{ return urd::map_children<Types, T>(detail::view_access::stored(source), scratch, source.context(), std::move(f)); }

/// map_children, but every flat_variant slot (one not inside another variant; any alternatives, children or not) is
/// replaced whole, in scratch: by f(urd::resolve(slot, context)) stored as the slot (urd::store), f called with the std::variant of the slot's
/// alternatives resolved (an empty slot throws std::bad_variant_access). f returns that variant, another of its
/// alternatives (a view or index of another alternative type), or anything else the slot's type stores or
/// one of its alternatives. The walk does not descend into a slot: the children (and nested variants) inside it are
/// f's to map. Children outside variants are replaced as map_children replaces them, so f is an overload set (or a
/// generic callback) taking both the views and the resolved variants.
template<typename Types, typename T, typename R, typename C, typename F>
R& map_variant_children(const R& source, R& scratch, const C& context, F f)
{
    detail::assign_members<T>(scratch, source);
    detail::walk_members<T>(scratch,
                            [&]<typename S>(S& slot)
                                requires(detail::child_of<S, Types> || FlatVariant<S>) { urd::store(slot, f(urd::resolve(std::as_const(slot), context))); });
    return scratch;
}

/// map_variant_children of the record a view reads, through its own context (detail::view_access).
template<typename Types, typename T, typename V, typename R, typename F>
R& map_variant_children(const V& source, R& scratch, F f)
{ return urd::map_variant_children<Types, T>(detail::view_access::record(source), scratch, source.context(), std::move(f)); }

namespace detail
{
[[noreturn]] inline missing_key child_without_key()
{ throw std::invalid_argument("urd::pack: a child that is no key and holds no index that is its whole key (a row's) is interned first"); }

/// Whether a record or a builder R holds its whole key in its member `index` (a kind numbered by its store: not a
/// row's, whose key has its relation's part too).
template<typename R>
concept HoldsWholeKey = HoldsIndex<R> && std::same_as<std::remove_cvref_t<decltype(std::declval<const R&>().index)>, key_t<kind_of_t<R>>>;
}  // namespace detail

/// The record of a builder, as it stands: each field in step with the builder's, each child as the key it has (an
/// interned child's key; a built child's builder's own index, which is none where that builder is not interned; a
/// record's own likewise), builders held in place as their records; its own index the builder's. A built or held child
/// whose index is not its whole key (a row's) has none to give: std::invalid_argument (it is interned first).
template<typename T, typename C>
data<T> pack(const builder<T, C>& built)
{
    auto record = data<T>();
    urd::map_children(built,
                      record,
                      []<typename Form>(Form& form)
                      {
                          using Plain = std::remove_const_t<Form>;
                          if constexpr (Key<Plain>)
                              return Plain(form);
                          else if constexpr (detail::HoldsWholeKey<Plain>)
                              return form.index;
                          else
                              return detail::child_without_key();
                      });
    if constexpr (HoldsIndex<data<T>> && HoldsIndex<builder<T, C>>)
        record.index = built.index;
    return record;
}

/// pack of the builder a view reads.
template<BuilderView V>
data<view_kind_t<V>> pack(const V& view)
{ return urd::pack(urd::record(view)); }

/// The record an interned view reads, read out of its stored form field by field (urd::stored_field: in place for a
/// record held whole, by value from a record laid out by its store); its own index the view's key, where that is its
/// whole key (not a row's).
template<typename T, typename C, typename K>
    requires HandsOutRecordsBy<C, T, K>
data<T> pack(const index_view<T, C, K>& view)
{
    auto record = data<T>();
    detail::assign_fields_from<T>(record, detail::view_access::stored(view));
    if constexpr (detail::HoldsWholeKey<data<T>> && std::same_as<K, key_t<T>>)
        record.index = view.index();
    return record;
}

/// The record a view of a record holds (a held child's), copied (urd::clone).
template<typename T, typename C>
data<T> pack(const borrowed_view<T, C, data<T>>& view)
{ return urd::clone(urd::record(view)); }

namespace detail
{
/// Whether a form V of a child view packs: urd::pack as declared up to here (a builder's, a view's), which a child
/// view's own overload below requires of its forms.
template<typename V>
concept PackableForm = requires(const V& view) { urd::pack(view); };
}  // namespace detail

/// The record a child view reads: pack of the form it holds, where each of its forms packs (detail::PackableForm).
template<typename T, typename... Vs>
    requires(detail::PackableForm<Vs> && ...)
data<T> pack(const child_view<T, Vs...>& view)
{
    return urd::visit_view(view, [](const auto& form) -> data<T> { return urd::pack(form); });
}

/// Whether a view V packs (urd::pack takes it): defined after every overload of urd::pack, since the qualified call
/// finds only the overloads declared before it.
template<typename V>
concept Packable = requires(const V& view) { urd::pack(view); };

}  // namespace urd

/// A variant_child reads as the variant of its alternatives' built forms (std::variant_size, std::variant_alternative).
template<typename C, typename... Ms>
struct std::variant_size<urd::variant_child<C, Ms...>> : std::variant_size<typename urd::variant_child<C, Ms...>::variant_type>
{
};

template<std::size_t I, typename C, typename... Ms>
struct std::variant_alternative<I, urd::variant_child<C, Ms...>> : std::variant_alternative<I, typename urd::variant_child<C, Ms...>::variant_type>
{
};
