// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// A child of a builder (urd::child): what a builder's field holds where its record holds the key of an interned kind,
// the key or a builder of its own, and, for a builder-only kind, a builder; read through the context its record is.
//

#pragma once

#include "urd/elements/child_detail.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/handle.hpp"
#include "urd/elements/index.hpp"
#include "urd/elements/less.hpp"
#include "urd/elements/view_decl.hpp"

#include <boost/mp11/algorithm.hpp>
#include <boost/mp11/bind.hpp>
#include <boost/mp11/list.hpp>
#include <boost/mp11/set.hpp>
#include <compare>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <variant>

namespace urd
{

/// A deep copy, and a deep copy into an existing value: a child's copy constructor and copy assignment, defined in
/// urd/elements/clone.hpp (which urd/elements/children.hpp includes), where a child is copied.
template<typename V>
V clone(const V& value);
template<typename V>
void clone_into(const V& from, V& into);

/// A child of a builder, read through its own context C (urd::child names it from the context of the builder that holds
/// it): a std::variant (std::get, std::visit read it) of its key K (an interned kind's; the none key until one is given)
/// or a builder of its own, or, of a builder-only kind, the builder alone. It default-constructs as its first
/// alternative, empty, and is assigned what it is given where it takes it (no conversion otherwise): a key, the view of
/// an interned record of T or what a repository's insert returns (that view or key and whether it was created), its
/// key; a builder (its handle, moved in), that.
template<DeclaresStorage T, typename C, std::regular K = key_t<T>>
class basic_child : public detail::child_forms<T, C, K>::type
{
    static_assert(!InternedKind<T> || stored_record<T>, "urd::child: an interned kind has a stored record (data<T>)");
    static_assert(!BuilderOnlyKind<T> || !RecordFields<T>, "urd::child: a builder-only kind has no record (no data<T>)");

public:
    using variant_type = typename detail::child_forms<T, C, K>::type;
    /// The kind it holds.
    using kind_type = T;
    /// Its key's type (an interned kind's).
    using key_type = K;

    using variant_type::variant_type;

    basic_child() = default;

    /// Its alternative as a std::variant holds it (what a resolution stores).
    basic_child(variant_type&& forms) : variant_type(std::move(forms)) {}

    /// A copy: a builder copied into a slot of its own of the same pool (urd::clone), a key as it is.
    basic_child(const basic_child& other) : variant_type(static_cast<variant_type&&>(urd::clone(other))) {}

    /// A copy into this child: into the builder it holds where it holds one, its buffers kept (urd::clone_into), a copy
    /// of its own otherwise.
    basic_child& operator=(const basic_child& other)
    {
        urd::clone_into(other, *this);
        return *this;
    }

    basic_child(basic_child&&) noexcept = default;
    basic_child& operator=(basic_child&&) noexcept = default;
    ~basic_child() = default;

    /// Its alternative as a std::variant holds it (what a resolution stores).
    basic_child& operator=(variant_type&& other)
    {
        variant_type::operator=(std::move(other));
        return *this;
    }

    basic_child& operator=(K key)
        requires InternedKind<T>
    {
        this->template emplace<K>(key);
        return *this;
    }

    template<typename V>
    basic_child& operator=(const index_view<T, V, K>& view)
        requires InternedKind<T>
    { return *this = view.index(); }

    template<typename I>
    basic_child& operator=(const std::pair<I, bool>& inserted)
        requires InternedKind<T>
    { return *this = inserted.first; }

    basic_child& operator=(built_child<T, C>&& built)
    {
        this->template emplace<built_child<T, C>>(std::move(built));
        return *this;
    }
};

/// Whether B is a child (urd::child): a record's key as a builder holds it, in one of the forms it takes.
template<typename B>
concept Child = detail::child_type<B>;

/// The builder a child holds, to fill: where it holds none (it holds its key, or an empty handle), the one
/// `make` gives (a function of no argument that returns a built_child: the heap's make_owned, any other maker).
template<typename T, typename C, typename K, std::invocable Make>
builder<T, C>& builder_of(basic_child<T, C, K>& held, Make make)
{
    // One of its own where it holds its key, or no builder yet (a builder-only kind's child starts empty).
    if (const auto* built = std::get_if<built_child<T, C>>(&held); built == nullptr || !*built)
        held.template emplace<built_child<T, C>>(make());
    return *std::get<built_child<T, C>>(held);
}

/// Whether Pool hands out handles of its slots (a Store of slots: make_handle()).
template<typename Pool>
concept HandsOutHandles = requires(Pool& pool) { pool.make_handle(); };

/// The builder a child holds, to fill: a new one from `pool` (a Store of slots of builder<T, C>) where it holds none.
template<typename T, typename C, typename K, HandsOutHandles Pool>
builder<T, C>& builder_of(basic_child<T, C, K>& held, Pool& pool)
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
builder<T, C>& builder_of(basic_child<T, C, K>& held, Storage& storage)
{
    return urd::builder_of(held, [&storage]() -> built_child<T, C> { return storage.template checkout<T>(); });
}

/// The builder a child holds, to write in place: std::bad_variant_access where it holds its key (its context unpacks it
/// first: urd::unpacked).
template<typename T, typename C, typename K>
builder<T, C>& built(basic_child<T, C, K>& held)
{ return *std::get<built_child<T, C>>(held); }

template<typename T, typename C, typename K>
const builder<T, C>& built(const basic_child<T, C, K>& held)
{ return *std::get<built_child<T, C>>(held); }

/// The key a child holds, to read: std::bad_variant_access where it holds its builder (its context interns it first:
/// urd::intern_children).
template<typename T, typename C, typename K>
const K& held_key(const basic_child<T, C, K>& held)
{ return std::get<K>(held); }

/// Every built child of `children` interned into `context` (its record scratched from `storage`: context.insert), held
/// as its key; its builder back to its pool.
template<typename T, typename C, typename K, typename Storage>
    requires requires(C& context, builder<T, C>& built, Storage& storage) { context.insert(built, storage).first.index(); }
void intern_children(std::span<basic_child<T, C, K>> children, C& context, Storage& storage)
{
    for (auto& held : children)
        if (std::holds_alternative<built_child<T, C>>(held))
        {
            const auto key = context.insert(urd::built(held), storage).first.index();
            held.template emplace<K>(key);
        }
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

/// A child of kind T held by a builder read through C (the context of the builder that holds it): urd::basic_child read
/// through the context its record is read through (child_context: C itself, or a repository C nests, as the key's view
/// is). What a builder's field holds where its record holds T's key, and, for a builder-only kind, where the builder
/// holds a builder of T.
template<typename T, typename C, typename K = key_t<T>>
using child = basic_child<T, child_context_t<K, C>, K>;

/// A builder's counterpart of a record's urd::index_variant<L> (L a boost::mp11 list of kinds): a std::variant of a child
/// of each kind, in the list's order, held by a builder read through C.
template<typename L, typename C>
using child_variant = boost::mp11::mp_rename<boost::mp11::mp_transform_q<boost::mp11::mp_bind_back<child, C>, L>, std::variant>;

template<typename E, typename... Rs>
class child_range;

/// A child of kind T read through its context C, its key K: the view of what it holds (its key's view, or its builder's:
/// detail::child_views), read with T's getters. Its record is named data<T> (the mixin's members name its fields), or,
/// for a builder-only kind, its builder; each member is read from the form
/// it holds, at the same field (a builder's fields are its record's, in order), and unified across the forms: a value as
/// it is, a nested child as a child view, a range as a child range, an optional or a variant value element-wise. It
/// compares and hashes as the view of the form it holds (its form and that view's identity).
template<DeclaresStorage T, typename C, std::regular K>
class child_view : public view_mixin<T, child_view<T, C, K>>, public compared_by_identity<child_view<T, C, K>>
{
public:
    using value_type = T;
    using record_type = std::conditional_t<RecordFields<T>, data<T>, builder<T, C>>;
    using form_type = typename detail::child_views<T, C, K>::type;
    static_assert(boost::mp11::mp_is_set<form_type>::value, "urd::child_view: each form once");

    explicit child_view(form_type form) : m_form(std::move(form)) {}

    /// The view of the form it holds.
    [[nodiscard]] const form_type& form() const noexcept { return m_form; }

    /// Its key, as urd::pack reads a child: the key it holds, or its builder's own index (none where that builder is not
    /// interned yet). Only of a kind with a key (stored_record) its store numbers (its key its own index: not
    /// a row's, whose key has its relation's part too); a child view of another kind gives none.
    [[nodiscard]] key_t<T> index() const
        requires(stored_record<T> && std::same_as<key_t<T>, key<T>>)
    {
        return std::visit(
            []<typename V>(const V& view) -> key_t<T>
            {
                if constexpr (Indexed<V>)
                    return view.index();
                else if constexpr (detail::HoldsWholeKey<record_of<V>>)
                    return detail::view_access::record(view).index;
                else
                    static_assert(false, "urd::child_view::index: each form of a kind with a key holds its index");
            },
            m_form);
    }

    /// The context it is read through.
    [[nodiscard]] const C& context() const
    {
        return std::visit([](const auto& view) -> const C& { return view.context(); }, m_form);
    }

    /// The member Member (a member of its record_type) of the form it holds, unified across the forms: as it is (a
    /// reference stays one) where every form gives the same type.
    template<auto Member>
    [[nodiscard]] decltype(auto) member() const
    {
        constexpr auto position = detail::field_position<record_type, Member>();
        static_assert(position < detail::field_count<record_type>(), "urd::child_view::member: a member of one of its record's fields");
        using Results = typename detail::member_results<form_type, position>::type;
        using U = std::conditional_t<boost::mp11::mp_size<boost::mp11::mp_unique<Results>>::value == 1,
                                     boost::mp11::mp_front<Results>,
                                     boost::mp11::mp_apply<detail::unified_t, Results>>;
        return std::visit(
            [](const auto& view) -> U
            {
                using View = std::remove_cvref_t<decltype(view)>;
                if constexpr (boost::mp11::mp_size<boost::mp11::mp_unique<Results>>::value == 1)
                    return view.template member<detail::field_member<record_of<View>, position>()>();
                else
                    return detail::unify<U>(view.template member<detail::field_member<record_of<View>, position>()>());
            },
            m_form);
    }

    /// Whether it holds the form `view` is a view of, and reads what that view reads.
    template<typename V>
        requires boost::mp11::mp_set_contains<form_type, V>::value
    [[nodiscard]] friend bool operator==(const child_view& child, const V& view)
    {
        const auto* held = std::get_if<V>(&child.m_form);
        return held != nullptr && *held == view;
    }

    /// Its identity: the form it holds and that form's view (so it compares as the view of its form does; an interned
    /// child and a built one are different readings, whatever their fields).
    static constexpr auto identifying_members() noexcept
    {
        return Members<[](const child_view& view) -> const form_type& { return view.form(); }> {};
    }

private:
    form_type m_form;
};

/// A range of children (a member of a child's forms that is a range in each), read as child views: the range of the form
/// the child holds, its elements unified (detail::unify). As capable as its forms' ranges together: a forward range, a
/// random-access one (operator[], iterator arithmetic) where every form's is, sized where every form's is.
template<typename E, typename... Rs>
class child_range : public std::ranges::view_base
{
    static constexpr bool random_access = (std::ranges::random_access_range<const Rs> && ...);

public:
    using form_type = std::variant<Rs...>;

    class iterator
    {
        using positions = std::variant<std::ranges::iterator_t<const Rs>...>;

    public:
        using value_type = E;
        using difference_type = std::ptrdiff_t;
        using iterator_concept = std::conditional_t<random_access, std::random_access_iterator_tag, std::forward_iterator_tag>;
        using iterator_category = iterator_concept;

        iterator() = default;

        explicit iterator(positions at) : m_at(std::move(at)) {}

        [[nodiscard]] E operator*() const
        {
            return std::visit([](const auto& at) { return detail::unify<E>(*at); }, m_at);
        }

        iterator& operator++()
        {
            std::visit([](auto& at) { ++at; }, m_at);
            return *this;
        }

        iterator operator++(int)
        {
            auto previous = *this;
            ++*this;
            return previous;
        }

        iterator& operator--()
            requires random_access
        {
            std::visit([](auto& at) { --at; }, m_at);
            return *this;
        }

        iterator operator--(int)
            requires random_access
        {
            auto previous = *this;
            --*this;
            return previous;
        }

        iterator& operator+=(difference_type offset)
            requires random_access
        {
            std::visit([offset](auto& at) { at += offset; }, m_at);
            return *this;
        }

        iterator& operator-=(difference_type offset)
            requires random_access
        { return *this += -offset; }

        [[nodiscard]] E operator[](difference_type offset) const
            requires random_access
        { return *(*this + offset); }

        [[nodiscard]] friend iterator operator+(iterator at, difference_type offset)
            requires random_access
        { return at += offset; }

        [[nodiscard]] friend iterator operator+(difference_type offset, iterator at)
            requires random_access
        { return at += offset; }

        [[nodiscard]] friend iterator operator-(iterator at, difference_type offset)
            requires random_access
        { return at -= offset; }

        /// The distance between two positions in one range (of the same form).
        [[nodiscard]] friend difference_type operator-(const iterator& lhs, const iterator& rhs)
            requires random_access
        {
            return std::visit(
                [](const auto& left, const auto& right) -> difference_type
                {
                    if constexpr (std::same_as<decltype(left), decltype(right)>)
                        return static_cast<difference_type>(left - right);
                    else
                        throw std::bad_variant_access();  // positions in ranges of different forms
                },
                lhs.m_at,
                rhs.m_at);
        }

        friend bool operator==(const iterator& lhs, const iterator& rhs) { return lhs.m_at == rhs.m_at; }

        friend std::strong_ordering operator<=>(const iterator& lhs, const iterator& rhs)
            requires random_access
        {
            const auto distance = lhs - rhs;
            return distance < 0 ? std::strong_ordering::less : distance > 0 ? std::strong_ordering::greater : std::strong_ordering::equal;
        }

    private:
        positions m_at;
    };

    child_range() = default;

    explicit child_range(form_type form) : m_form(std::move(form)) {}

    [[nodiscard]] iterator begin() const
    {
        return at([](const auto& range) { return std::ranges::begin(range); });
    }

    [[nodiscard]] iterator end() const
    {
        return at([](const auto& range) { return std::ranges::end(range); });
    }

    [[nodiscard]] std::size_t size() const
        requires(std::ranges::sized_range<const Rs> && ...)
    {
        return std::visit([](const auto& range) { return static_cast<std::size_t>(std::ranges::size(range)); }, m_form);
    }

    [[nodiscard]] bool empty() const { return begin() == end(); }

    /// Its element at `position`, read from the form's range directly.
    [[nodiscard]] E operator[](std::size_t position) const
        requires random_access
    {
        return std::visit([position](const auto& range)
                          { return detail::unify<E>(*std::ranges::next(std::ranges::begin(range), static_cast<std::ptrdiff_t>(position))); },
                          m_form);
    }

private:
    /// The iterator `f` gives for the range of the form held, at the form's position (forms whose ranges share an
    /// iterator type stay apart).
    template<typename F>
    [[nodiscard]] iterator at(F f) const
    {
        return [&]<std::size_t... I>(std::index_sequence<I...>)
        {
            auto result = std::optional<iterator>();
            ((m_form.index() == I ? (result.emplace(std::variant<std::ranges::iterator_t<const Rs>...>(std::in_place_index<I>, f(std::get<I>(m_form)))), 0) :
                                    0),
             ...);
            return std::move(*result);
        }(std::make_index_sequence<sizeof...(Rs)> {});
    }

    form_type m_form;
};

template<typename E, typename... Rs>
inline constexpr bool value_range<child_range<E, Rs...>> = true;

/// A child resolved through a context (a builder's member): the child view of the view what it holds resolves to (its
/// key its index_view, a builder the builder's view). Written back from a child view as from the variant it is
/// (detail::variant_resolution::stored).
template<typename U, typename C, typename K>
struct resolution<basic_child<U, C, K>> : detail::child_resolution<basic_child<U, C, K>, typename basic_child<U, C, K>::variant_type>
{
};

/// Whether V is a child view (a child resolved), whose form a reader visits (urd::visit_view).
template<typename V>
concept ChildView = detail::is_child_view<std::remove_cvref_t<V>>;

/// The kind a child view reads and the context it reads through.
template<typename T, typename C, typename K>
struct view_kind<child_view<T, C, K>>
{
    using type = T;
};

template<typename T, typename C, typename K>
struct view_context<child_view<T, C, K>>
{
    using type = C;
};

/// A child view reads a T (urd::ReadsAs), as the views of its forms do.
template<typename T, typename C, typename K>
inline constexpr bool views_of<child_view<T, C, K>, T> = true;

/// f of the view the child holds.
template<typename T, typename C, typename K, typename F>
decltype(auto) visit_view(const child_view<T, C, K>& view, F&& f)
{ return std::visit(std::forward<F>(f), view.form()); }

/// The key of the record a child view reads, where it reads an interned one: std::bad_variant_access where it reads a
/// builder (as held_key of its child).
template<typename T, typename C, typename K>
K held_key(const child_view<T, C, K>& view)
{
    return std::visit(
        []<typename V>(const V& form) -> K
        {
            if constexpr (Indexed<V>)
                return form.index();
            else
                throw std::bad_variant_access();
        },
        view.form());
}

/// The builder's view a reading reads: the reading itself where it is one; of a resolved child or a child view, the
/// view of the builder it holds, std::bad_variant_access where it holds its key. What a
/// reader that works on built records takes out of a child, without naming the view.
template<BuilderView V>
V built_view(const V& view)
{ return view; }

template<View... Vs>
auto built_view(const std::variant<Vs...>& views)
{ return detail::form_view<detail::reads_builder>(views); }

template<typename T, typename C, typename K>
borrowed_view<T, C, builder<T, C>> built_view(const child_view<T, C, K>& view)
{ return urd::built_view(view.form()); }

/// The interned view a reading of a T reads: an interned one as it is; of a resolved child or a child view, the form
/// that has a key (a built one has none, its holder's: std::bad_variant_access).
template<typename T, typename C, typename K>
index_view<T, C, K> interned_view(const index_view<T, C, K>& interned)
{ return interned; }

template<View... Vs>
auto interned_view(const std::variant<Vs...>& reading)
{ return detail::form_view<detail::is_index_view>(reading); }

template<InternedKind T, typename C, typename K>
index_view<T, C, K> interned_view(const child_view<T, C, K>& reading)
{ return urd::interned_view(reading.form()); }

/// A child written from a reading of its kind, as build_from copies a child from another builder's: the key of the
/// record it reads where that is interned (interned_view; a built one is its holder's, not copied).
template<InternedKind U, typename C, typename K, ReadsAs<U> R>
void copy_child(basic_child<U, C, K>& target, const R& reading)
{ target.template emplace<K>(urd::interned_view(reading).index()); }

/// Whether a reading of a T (a view of it, or a resolved child: the variant of the views of its forms) reads the
/// interned record `interned` (the same context, the same key): a built record is another record, even of the
/// same values.
template<typename T, typename C, typename K, ReadsAs<T> R>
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

}  // namespace urd

/// A child reads as the variant of its forms (std::variant_size, std::variant_alternative).
template<typename T, typename C, typename K>
struct std::variant_size<urd::basic_child<T, C, K>> : std::variant_size<typename urd::basic_child<T, C, K>::variant_type>
{
};

template<std::size_t I, typename T, typename C, typename K>
struct std::variant_alternative<I, urd::basic_child<T, C, K>> : std::variant_alternative<I, typename urd::basic_child<T, C, K>::variant_type>
{
};
