// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "urd/elements/child.hpp"
#include "urd/elements/children.hpp"
#include "urd/elements/clone.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/flat_containers.hpp"
#include "urd/elements/handle.hpp"
#include "urd/elements/hash.hpp"
#include "urd/elements/view.hpp"
#include "urd/format.hpp"
#include "urd/python/flat.hpp"
#include <cstddef>
#include <fmt/format.h>
#include <nanobind/nanobind.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/pair.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/tuple.h>
#include <nanobind/stl/variant.h>
#include <nanobind/stl/vector.h>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>

namespace urd::python
{
namespace nb = nanobind;

// The comparison and hash a bound class takes (urd/python/bindings.hpp).
template<typename V>
    requires urd::Identifiable<V>
nb::class_<V>& add_comparison(nb::class_<V>& cls);
template<typename V>
nb::class_<V>& add_hash(nb::class_<V>& cls);

namespace detail
{
/// A class bound once, by whichever module binds it first (a tag one library defines and another stores records of:
/// ygg::formalism::Object); every other module names that class. Empty where none is bound yet.
template<typename T>
std::optional<nb::class_<T>> bound_already(nb::module_& m, const std::string& name)
{
    if (const auto bound = nb::type<T>(); bound.is_valid())
    {
        m.attr(name.c_str()) = bound;
        return nb::borrow<nb::class_<T>>(bound);
    }
    return std::nullopt;
}

template<typename Tag>
nb::class_<urd::key<Tag>> bind_index_of(nb::module_& m)
{
    using T = urd::key<Tag>;
    const auto name = urd::name<Tag>() + (NumberedKind<Tag> ? "Index" : "Key");
    if (auto bound = detail::bound_already<T>(m, name))
        return *bound;
    auto cls = nb::class_<T>(m, name.c_str());
    cls.def(nb::init<>()).def("is_none", &T::is_none);
    add_comparison(cls);
    add_hash(cls);
    if constexpr (NumberedKind<Tag>)
    {
        // urd::index's own names: the default is none, value is the integer, int() and index() give it too.
        cls.def(nb::init<typename T::value_type>(), nb::arg("index"))
            .def("__int__", [](const T& i) { return i.value; })
            .def("__index__", [](const T& i) { return i.value; })
            .def_ro("value", &T::value)
            .def_ro_static("none_value", &T::none_value)
            .def("__repr__", [name](const T& i) { return name + "(" + std::to_string(static_cast<typename T::value_type>(i.value)) + ")"; });
    }
    else
        // A key whose value is its store's handle (urd::key_value_of): written, as a key is, with fmt.
        cls.def("__repr__", [name](const T& i) { return name + fmt::format("{}", i); });
    return cls;
}

/// A key of several indices (urd::key<Ts...>) under its name (<Name>Key, after its last tag): an __init__ from its
/// parts in order (each an index of its tag), parts() as the tuple of them, compared, hashed and written with fmt.
template<typename... Ts>
nb::class_<urd::key<Ts...>> bind_key(nb::module_& m)
{
    using K = urd::key<Ts...>;
    const auto name = urd::name<typename K::element_type>() + "Key";
    if (auto bound = detail::bound_already<K>(m, name))
        return *bound;
    auto cls = nb::class_<K>(m, name.c_str())
                   .def(nb::init<>())
                   .def(nb::init<urd::index<Ts>...>())
                   .def("parts", [](const K& key) { return nb::make_tuple(key.template get<Ts>()...); })
                   .def("is_none", &K::is_none);
    add_comparison(cls);
    add_hash(cls);
    cls.def("__str__", [](const K& key) { return fmt::format("{}", key); }).def("__repr__", [name](const K& key) { return name + fmt::format("{}", key); });
    return cls;
}

/// The binding of a key type: an index of a tag, or a key of several.
template<typename T>
struct key_binder
{
    static auto bind(nb::module_& m) { return detail::bind_index_of<T>(m); }
};

template<typename T, typename... Ts>
struct key_binder<urd::key<T, Ts...>>
{
    static auto bind(nb::module_& m) { return detail::bind_key<T, Ts...>(m); }
};
}  // namespace detail
}  // namespace urd::python

namespace urd::python
{
namespace detail
{
/// Whether a view owns its record (owning_view): bound beside a view of the same record that does not.
template<typename View>
inline constexpr bool owns_record = false;
template<typename T, typename C, typename R>
inline constexpr bool owns_record<owning_view<T, C, R>> = true;

/// Whether a view borrows its record (borrowed_view: of a data<T> or a builder<T, C>): bound beside the view of the same
/// record that holds its index, and beside the builder (bind_builder).
template<typename View>
inline constexpr bool borrows_record = false;
template<typename T, typename C, typename R>
inline constexpr bool borrows_record<borrowed_view<T, C, R>> = true;

/// Whether a view shares its record (shared_view): bound beside a view of the same record that borrows it.
template<typename View>
inline constexpr bool shares_record = false;
template<typename T, typename C, typename R>
inline constexpr bool shares_record<shared_view<T, C, R>> = true;
}  // namespace detail
}  // namespace urd::python

namespace urd::python
{
namespace detail
{
/// A parameter a function writes into that Python passes as a copy: a non-const lvalue reference to a type a caster
/// converts (a list, a dict, a set), not to a bound class (which Python shares, so that its writes are seen already).
template<typename A>
concept WrittenArgument = std::is_lvalue_reference_v<A> && !std::is_const_v<std::remove_reference_t<A>>
                          && !nb::detail::is_base_caster_v<nb::detail::make_caster<std::remove_cvref_t<A>>>;

/// Whether a function with the parameters Args writes into one of them (WrittenArgument).
template<typename... Args>
inline constexpr bool writes_any = (WrittenArgument<Args> || ...);

/// How a bound function takes a parameter: a written one by value (Python's copy, written by the call and returned), any
/// other as the function declares it.
template<typename A>
using taken_t = std::conditional_t<WrittenArgument<A>, std::remove_cvref_t<A>, A>;

/// What the parameter `argument` holds after the call where it is written (WrittenArgument), moved out; nothing otherwise.
template<typename A>
auto written_value(taken_t<A>& argument)
{
    if constexpr (WrittenArgument<A>)
        return std::tuple<taken_t<A>>(std::move(argument));
    else
        return std::tuple<>();
}

/// What a function that writes into a parameter returns to Python: its result (unless void), then what it wrote into
/// each written parameter, in their order; one value alone where only one is left, a tuple otherwise.
template<typename... Values>
auto returned_values(std::tuple<Values...>&& values)
{
    if constexpr (sizeof...(Values) == 1)
        return std::get<0>(std::move(values));
    else
        return std::move(values);
}

/// Calls `call` (a function given the parameters Args, taken as taken_t<Args> in `args`) and returns what Python gets
/// (returned_values): its result and the written parameters.
template<typename R, typename... Args, typename Call>
auto call_writing(Call call, taken_t<Args>&... args)
{
    if constexpr (std::is_void_v<R>)
    {
        call();
        return returned_values(std::tuple_cat(written_value<Args>(args)...));
    }
    else
    {
        std::remove_cvref_t<R> result = call();
        return returned_values(std::tuple_cat(std::tuple<std::remove_cvref_t<R>>(std::move(result)), written_value<Args>(args)...));
    }
}

/// A view's function F bound as a method of View: a member of its mixin called on the view, a free function with the
/// view first as it is. A reference it returns refers into the view's context (reference_internal: Python keeps the view
/// alive); a view or a value is returned as nanobind returns one (a view keeps its context alive, urd/python/owner.hpp).
/// A parameter it writes into that Python passes as a copy (WrittenArgument) is returned after its result (call_writing).
template<typename View, auto F, typename R, typename... Args>
constexpr auto method(R (* /*function*/)(const View&, Args...))
{
    if constexpr (writes_any<Args...>)
        return +[](const View& view, taken_t<Args>... args)
        { return call_writing<R, Args...>([&]() -> R { return F(view, std::forward<Args>(args)...); }, args...); };
    else
        return F;
}

template<typename View, auto F, typename R, typename C, typename... Args>
constexpr auto method(R (C::* /*member*/)(Args...) const)
{
    if constexpr (writes_any<Args...>)
        return +[](const View& view, taken_t<Args>... args)
        { return call_writing<R, Args...>([&]() -> R { return (view.*F)(std::forward<Args>(args)...); }, args...); };
    else
        return +[](const View& view, Args... args) -> R { return (view.*F)(std::forward<Args>(args)...); };
}

template<typename View, auto F, typename R, typename C, typename... Args>
constexpr auto method(R (C::* /*member*/)(Args...) const noexcept)
{
    if constexpr (writes_any<Args...>)
        return +[](const View& view, taken_t<Args>... args)
        { return call_writing<R, Args...>([&]() -> R { return (view.*F)(std::forward<Args>(args)...); }, args...); };
    else
        return +[](const View& view, Args... args) -> R { return (view.*F)(std::forward<Args>(args)...); };
}

template<typename View, auto F, typename R, typename... Args>
constexpr auto method(R (* /*function*/)(const View&, Args...) noexcept)
{
    if constexpr (writes_any<Args...>)
        return +[](const View& view, taken_t<Args>... args)
        { return call_writing<R, Args...>([&]() -> R { return F(view, std::forward<Args>(args)...); }, args...); };
    else
        return F;
}

/// A builder's mutator (bind_builder): a member that changes it, called on it; a parameter it writes into that Python
/// passes as a copy is returned after its result (call_writing).
template<typename View, auto F, typename R, typename C, typename... Args>
constexpr auto method(R (C::* /*member*/)(Args...))
{
    if constexpr (writes_any<Args...>)
        return +[](View& built, taken_t<Args>... args)
        { return call_writing<R, Args...>([&]() -> R { return (built.*F)(std::forward<Args>(args)...); }, args...); };
    else
        return +[](View& built, Args... args) -> R { return (built.*F)(std::forward<Args>(args)...); };
}

template<typename View, auto F, typename R, typename C, typename... Args>
constexpr auto method(R (C::* /*member*/)(Args...) noexcept)
{
    if constexpr (writes_any<Args...>)
        return +[](View& built, taken_t<Args>... args)
        { return call_writing<R, Args...>([&]() -> R { return (built.*F)(std::forward<Args>(args)...); }, args...); };
    else
        return +[](View& built, Args... args) -> R { return (built.*F)(std::forward<Args>(args)...); };
}

/// What a builder's mutator may keep pointers into: each argument it takes by reference (a repository its children are
/// read through, a Store its rows are drawn from), kept alive by the builder (nb::keep_alive<1, its position>; self is
/// 1). A view's function (its self const) keeps nothing.
template<typename Self, typename... Args, std::size_t... Is>
constexpr auto kept(std::index_sequence<Is...> /*positions*/)
{
    if constexpr (std::is_const_v<std::remove_reference_t<Self>>)
        return std::tuple<>();
    else
        return std::tuple_cat(std::conditional_t<std::is_lvalue_reference_v<Args>, std::tuple<nb::keep_alive<1, Is + 2>>, std::tuple<>>()...);
}

template<typename R, typename Self, typename... Args>
constexpr auto kept_of(R (* /*function*/)(Self, Args...))
{ return kept<Self, Args...>(std::index_sequence_for<Args...>()); }

template<typename R, typename Self, typename... Args>
constexpr auto kept_of(R (* /*function*/)(Self, Args...) noexcept)
{ return kept<Self, Args...>(std::index_sequence_for<Args...>()); }

/// What a function returns.
template<typename R, typename... Args>
R returned(R (* /*function*/)(Args...));
template<typename R, typename... Args>
R returned(R (* /*function*/)(Args...) noexcept);
}  // namespace detail
}  // namespace urd::python

namespace urd::python
{
namespace detail
{
template<typename B>
bool from_python(nb::handle value, B& target);

/// A builder read through one of its views (borrowed, owned, shared), where that view is bound: a copy of the builder.
template<typename View, typename U, typename C>
bool builder_from_view(nb::handle value, builder<U, C>& target)
{
    if (!nb::type<View>().is_valid() || !nb::isinstance<View>(value))
        return false;
    urd::clone_into(urd::record(nb::cast<const View&>(value)), target);
    return true;
}

/// A builder from Python: a builder of its kind, or one read through one of its views (borrowed, owned, shared), as a
/// copy. Whether it took it.
template<typename U, typename C>
bool copy_builder(nb::handle value, builder<U, C>& target)
{
    if (nb::isinstance<builder<U, C>>(value))
    {
        urd::clone_into(nb::cast<const builder<U, C>&>(value), target);
        return true;
    }
    return detail::builder_from_view<borrowed_view<U, C, builder<U, C>>>(value, target)
           || detail::builder_from_view<owning_view<U, C, builder<U, C>>>(value, target)
           || detail::builder_from_view<shared_view<U, C, builder<U, C>>>(value, target);
}

/// The conversion from Python of a child of kind U read through C (its key K), form by form: a copy of a builder of the
/// kind, walking its fields and through its children the builders of their kinds (where the kind has a builder), and of
/// a record of it (where it has one). One source of a binding library instantiates it for each kind of a context
/// (URD_PYTHON_CONVERSIONS, urd/python/conversion_instantiations.hpp), which its other sources declare: a source that
/// binds a builder then compiles its own kind's conversion, not those of every kind its children reach. A plain value
/// has no builder.
template<typename U, typename C, typename K = key_t<U>>
struct conversions
{
    /// A builder of the kind or a view of one, copied into a builder of its own. Whether it took it.
    static bool to_built(nb::handle value, built_child<U, C>& target)
        requires(!PlainValue<U>);
};

/// A child from Python: a builder of its kind or a view of one (a copy, owned by the child), or, of an interned kind, its
/// key (an index, or a view of an interned record, which converts to its key).
template<typename U, typename C, typename K>
bool child_from_python(nb::handle value, basic_child<U, C, K>& target)
{
    if (auto built = built_child<U, C>(); conversions<U, C, K>::to_built(value, built))
    {
        target.template emplace<built_child<U, C>>(std::move(built));
        return true;
    }
    if constexpr (InternedKind<U>)
    {
        if (auto key = K(); nb::try_cast(value, key))
        {
            target.template emplace<K>(key);
            return true;
        }
    }
    return false;
}

template<typename U, typename C, typename K>
bool conversions<U, C, K>::to_built(nb::handle value, built_child<U, C>& target)
    requires(!PlainValue<U>)
{
    auto built = builder<U, C>();
    if (!detail::copy_builder(value, built))
        return false;
    target = urd::make_owned<builder<U, C>>(std::move(built));
    return true;
}


/// Whether a builder's field holds a child, at any depth of its lists, optionals and variants: what nanobind
/// cannot cast whole (std::vector of a move-only element still says it is copy constructible).
template<typename B>
inline constexpr bool holds_children = Builder<B> || urd::detail::Handle<B>;
template<typename E, typename A>
inline constexpr bool holds_children<std::vector<E, A>> = holds_children<E>;
template<typename E>
inline constexpr bool holds_children<std::optional<E>> = holds_children<E>;
template<typename... Bs>
inline constexpr bool holds_children<std::variant<Bs...>> = (holds_children<Bs> || ...);
template<typename F, typename S>
inline constexpr bool holds_children<std::pair<F, S>> = holds_children<F> || holds_children<S>;
/// A child (urd::basic_child) holds children as its std::variant of forms does.
template<typename U, typename C, typename K>
inline constexpr bool holds_children<basic_child<U, C, K>> = holds_children<typename basic_child<U, C, K>::variant_type>;

template<typename B>
inline constexpr bool is_std_pair = false;
template<typename F, typename S>
inline constexpr bool is_std_pair<std::pair<F, S>> = true;

/// A std::vector of what holds children: built element by element; one of values nanobind casts whole.
template<typename B>
inline constexpr bool is_vector_of_children = false;
template<typename E, typename A>
inline constexpr bool is_vector_of_children<std::vector<E, A>> = holds_children<E>;

/// Whether the alternative at I of a variant takes the value (then held).
template<std::size_t I, typename... Bs>
bool alternative_at_from_python(nb::handle value, std::variant<Bs...>& target)
{
    auto alternative = std::variant_alternative_t<I, std::variant<Bs...>>();
    if (!detail::from_python(value, alternative))
        return false;
    target.template emplace<I>(std::move(alternative));
    return true;
}

/// The first alternative of a variant that takes the value: one fold over them (not a recursion through them).
template<typename... Bs>
bool alternative_from_python(nb::handle value, std::variant<Bs...>& target)
{
    return [&]<std::size_t... I>(std::index_sequence<I...> /*alternatives*/)
    { return (detail::alternative_at_from_python<I>(value, target) || ...); }(std::index_sequence_for<Bs...> {});
}

/// A builder's member from Python, as its type takes it: a child (child_from_python), a list of members element by
/// element, a pair of them member by member, an optional (None is empty), a variant by the first alternative that takes
/// it, anything else as nanobind casts it. Whether it took it.
template<typename B>
bool from_python(nb::handle value, B& target)
{
    if constexpr (Child<B>)
        return detail::child_from_python(value, target);
    else if constexpr (urd::StdVariant<B>)
        return detail::alternative_from_python(value, target);
    else if constexpr (urd::StdOptional<B>)
    {
        if (value.is_none())
        {
            target.reset();
            return true;
        }
        target.emplace();
        return detail::from_python(value, *target);
    }
    else if constexpr (is_std_pair<B> && holds_children<B>)
    {
        if (!nb::isinstance<nb::sequence>(value) || nb::isinstance<nb::str>(value) || nb::len(value) != 2)
            return false;
        return detail::from_python(value[0], target.first) && detail::from_python(value[1], target.second);
    }
    else if constexpr (is_vector_of_children<B>)
    {
        if (!nb::isinstance<nb::sequence>(value) || nb::isinstance<nb::str>(value))
            return false;
        auto result = B();
        for (const auto element : value)
        {
            result.emplace_back();
            if (!detail::from_python(element, result.back()))
                return false;
        }
        target = std::move(result);
        return true;
    }
    else if constexpr (std::copy_constructible<B>)
        return nb::try_cast(value, target);
    else
        return false;  // a form with no Python value (a relation's ordered rows): its builder's mutators make it
}
}  // namespace detail
}  // namespace urd::python
