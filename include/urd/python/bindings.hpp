// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// nanobind helpers for urd's elements: records and indices compare and hash as urd says, records are built from views,
// and a record is bound by bind_data, its builder by bind_builder, its views by bind_view.

#include "urd/elements/child.hpp"
#include "urd/elements/children.hpp"
#include "urd/elements/clone.hpp"
#include "urd/elements/concepts.hpp"
#include "urd/elements/flat_containers.hpp"
#include "urd/elements/handle.hpp"
#include "urd/elements/hash.hpp"
#include "urd/elements/view.hpp"
#include "urd/format.hpp"
#include "urd/python/bindings_detail.hpp"
#include "urd/python/flat.hpp"

#include <cstddef>
#include <cstdint>
#include <fmt/format.h>
#include <iterator>
#include <nanobind/nanobind.h>
#include <nanobind/operators.h>
// A builder's fields are std's containers (the counterparts of its record's): its view's getters return them
#include <nanobind/stl/optional.h>
#include <nanobind/stl/pair.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/variant.h>
#include <nanobind/stl/vector.h>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>

NAMESPACE_BEGIN(NB_NAMESPACE)
NAMESPACE_BEGIN(detail)

/// A builder is copied as urd copies it (urd::CopiedAsIs): one holding a child of its own is move-only, which a
/// sequence Store of children does not tell (it reports itself copyable whatever its elements); nanobind would copy it.
template<typename T, typename C>
struct is_copy_constructible<urd::builder<T, C>> : std::bool_constant<urd::CopiedAsIs<urd::builder<T, C>>>
{
};

/// A child view (urd::child resolved) is handed out as the view of the form it holds, and taken from Python as the view
/// of any of its forms (nanobind's variant caster over them).
template<typename T, typename C, typename K>
struct type_caster<urd::child_view<T, C, K>>
{
    using Value = urd::child_view<T, C, K>;
    using Forms = typename Value::form_type;
    static constexpr auto Name = make_caster<Forms>::Name;
    template<typename U>
    using Cast = movable_cast_t<U>;

    template<typename U>
    static constexpr bool can_cast()
    { return true; }

    explicit operator Value*() { return &*value; }

    explicit operator Value&() { return *value; }

    explicit operator Value&&() { return std::move(*value); }

    bool from_python(handle src, uint32_t flags, cleanup_list* cleanup) noexcept
    {
        auto forms = make_caster<Forms>();
        if (!forms.from_python(src, flags, cleanup))
            return false;
        value.emplace(static_cast<Forms&>(forms));
        return true;
    }

    /// A child view is a temporary (a getter's result): the view of its form is handed over as a copy of its own,
    /// moved (a reference to the temporary's form would dangle).
    template<typename U>
    static handle from_cpp(const U& view, rv_policy /*policy*/, cleanup_list* cleanup) noexcept
    { return make_caster<Forms>::from_cpp(Forms(view.form()), rv_policy::move, cleanup); }

    std::optional<Value> value;
};

NAMESPACE_END(detail)
NAMESPACE_END(NB_NAMESPACE)

namespace urd::python
{
namespace nb = nanobind;

template<typename V>
    requires urd::Identifiable<V>
nb::class_<V>& add_comparison(nb::class_<V>& cls)
{
    // Nanobind adds __eq__ after type creation, so mirror Python's default: unhashable unless add_hash() opts back in.
    cls.attr("__hash__") = nb::none();

    // NOLINTNEXTLINE(misc-redundant-expression): nanobind's operator syntax names the operator to bind, it compares nothing
    return cls.def(nb::self == nb::self).def(nb::self < nb::self).def(nb::self <= nb::self).def(nb::self > nb::self).def(nb::self >= nb::self);
}

template<typename V>
nb::class_<V>& add_hash(nb::class_<V>& cls)
{
    return cls.def("__hash__", [](const V& self) { return urd::Hash<V> {}(self); });
}

/// __str__ and __repr__, each V written with fmt; a class with a bound base is written as itself, not as its base.
template<typename V, typename... Bases>
nb::class_<V, Bases...>& add_print(nb::class_<V, Bases...>& cls)
{
    static_assert(fmt::is_formattable<V>::value, "urd::python::add_print: V is written with fmt: specialize fmt::formatter for it");
    return cls.def("__str__", [](const V& self) { return fmt::format("{}", self); }).def("__repr__", [](const V& self) { return fmt::format("{}", self); });
}

/// A sequence: len(self), self[index] (from the end where negative) and iteration.
template<typename V>
    requires std::ranges::random_access_range<const V> && std::ranges::sized_range<const V>
nb::class_<V>& add_sequence(nb::class_<V>& cls)
{
    using Element = std::remove_cvref_t<std::ranges::range_reference_t<const V>>;
    return cls.def("__len__", [](const V& self) { return std::ranges::size(self); })
        .def(
            "__getitem__",
            [](const V& self, nb::ssize_t index) -> decltype(auto)
            {
                const auto size = std::ranges::ssize(self);
                if (index < -size || index >= size)
                    throw nb::index_error();
                return *std::ranges::next(std::ranges::begin(self), index < 0 ? index + size : index);
            },
            nb::rv_policy::reference_internal)
        // Python's own iterator over __len__ and __getitem__.
        .def("__iter__", [](nb::handle_t<V> self) { return nb::typed<nb::iterator, Element>(nb::steal<nb::iterator>(PySeqIter_New(self.ptr()))); });
}

/// An integer of its own type (a struct of one unsigned `value`): int(), index() and value give it, written as
/// <name>(<value>).
template<typename T>
nb::class_<T>& add_integer(nb::class_<T>& cls, std::string name)
{
    return cls.def("__int__", [](const T& i) { return i.value; })
        .def("__index__", [](const T& i) { return i.value; })
        .def_ro("value", &T::value)
        .def("__repr__", [name = std::move(name)](const T& i) { return name + "(" + std::to_string(static_cast<std::uint64_t>(i.value)) + ")"; });
}

/// The fields of a record or key (urd::Fields), each read and written under its name, and an __init__ from them (below).
template<typename Data>
    requires HasFields<Data>
void bind_fields(nb::class_<Data>& cls);

/// A view of a record, a builder or a record held elsewhere, under its name (below); bind_builder binds its builder's.
template<typename View>
    requires HasFields<record_of<View>>
void bind_view(nb::module_& m);

/// Binds a key, the one way a key is bound: an index, urd::key<Tag> of a tag, under <name>Index (std::string(Tag::name)); or
/// a key of several indices, urd::key<Ts...>, under <name>Key (its last tag's name), from its parts. A record's index is
/// bound before bind_data of the record; a key is bound once, by whichever module binds it first, every other names that
/// class.
template<typename T>
auto bind_index(nb::module_& m)
{ return detail::key_binder<T>::bind(m); }

/// Whether Python gives a member of type M as a value: anything but a flat container of move-only records, whose
/// elements Python lists hand over only by copy (as nanobind's std::vector: a successor's distributions).
template<typename M>
inline constexpr bool python_settable = CopiedAsIs<M> || !(FlatSequenceStore<M> || FlatOptional<M> || FlatPair<M> || FlatVariant<M>);

/// The fields of record Data (urd::Fields), each an attribute under its name (written where Python gives its value),
/// and an __init__ from their values, in order, where Python gives each.
template<typename Data>
    requires HasFields<Data>
void bind_fields(nb::class_<Data>& cls)
{
    // Read in place, written as a clone (urd::clone: a copy where it is copyable, field by field where it is a move-only
    // record, a plan).
    for_each_field<Data>(
        [&]<typename F>()
        {
            const auto get = [](const Data& data) -> const member_type_t<F::member>& { return data.*F::member; };
            if constexpr (python_settable<member_type_t<F::member>>)
                cls.def_prop_rw(
                    F::c_name,
                    get,
                    [](Data& data, const member_type_t<F::member>& value) { urd::clone_into(value, data.*F::member); },
                    nb::rv_policy::reference_internal);
            else
                cls.def_ro(F::c_name, F::member);
        });
    [&]<typename... Fs>(Fields<Fs...> /*fields*/)
    {
        if constexpr ((python_settable<member_type_t<Fs::member>> && ...))
            cls.def("__init__", [](Data* self, const member_type_t<Fs::member>&... values) { new (self) Data(urd::clone(values)...); }, nb::arg(Fs::c_name)...);
    }(typename Data::fields {});
}

/// A view's getters, <name> for each field of its record: the field resolved through the view's context.
template<typename View>
    requires HasFields<record_of<View>>
void bind_field_getters(nb::class_<View>& cls)
{
    // A field read in place (a reference into the view's record or context: a plan, a value of fields) is returned as
    // that reference, kept alive by the view (reference_internal), never copied: a move-only value has no copy; one
    // resolved (a view) is returned by value, moved.
    for_each_field<record_of<View>>([&]<typename F>() { cls.def(F::c_name, &View::template member<F::member>, nb::rv_policy::reference_internal); });
}

/// Binds the record T as <name>Data (std::string(T::name)), the one way a record is bound: an __init__ from its fields in
/// order, each field read and written under its name, compared by its identifying members, written with fmt. Every name
/// follows the record's tag and fields, so no binding names a record or a field by hand. A record that holds its index
/// has it bound first (bind_index<T>); its builder (bind_builder) and its views (bind_view) are bound after it.
template<typename T>
    requires HasFields<urd::data<T>>
nb::class_<urd::data<T>> bind_data(nb::module_& m)
{
    const auto name = std::string(T::name);
    if constexpr (urd::SelfIndexed<T>)
    {
        if (!nb::type<urd::key<T>>().is_valid())
            throw std::logic_error("urd::python::bind_data: " + name + " holds its index: bind it first (bind_index<T>).");
    }
    auto data = nb::class_<urd::data<T>>(m, (name + "Data").c_str()).def(nb::init<>());
    bind_fields(data);
    add_comparison(data);
    add_print(data);
    return data;
}

/// Each function a view's mixin lists (urd::Functions), a method of View under its listed name. A parameter it writes
/// into that Python passes as a copy (a non-const reference to a list, dict or set: detail::WrittenArgument) is
/// returned: its result first (unless void), then each written parameter in order; one value alone, a tuple otherwise.
template<typename View>
void bind_functions(nb::class_<View>& cls)
{
    if constexpr (HasFunctions<View>)
        for_each_function<View>(
            [&]<typename F>()
            {
                constexpr auto bound = detail::method<View, F::pointer>(F::pointer);
                // Each parameter under its C++ name (urd::arg), so that Python passes it by keyword too.
                F::with_arguments(
                    [&]<typename... Args>()
                    {
                        std::apply(
                            [&](auto... keep)
                            {
                                if constexpr (std::is_lvalue_reference_v<decltype(detail::returned(bound))>)
                                    cls.def(F::c_name, bound, nb::arg(Args::c_name)..., nb::rv_policy::reference_internal, keep...);
                                else
                                    cls.def(F::c_name, bound, nb::arg(Args::c_name)..., keep...);
                            },
                            detail::kept_of(bound));
                    });
            });
}

/// Binds the builder<T, C> under <name>Builder (std::string(T::name)), the one way a builder is bound: an __init__ that takes
/// each field by its name, every one optional (empty where it is not given: its default is `...`, so that an explicit
/// None is a value, an optional's empty one, and nothing else's); set_<field>(value) for each field; the
/// mutators its functions() lists, under their names; and view(context), its view through a context
/// (<name>BuilderView, bound here too), which every read goes through, as a record's do. A field takes what its type holds, none of it
/// read through a context: a child a key (an index, or a view of one) or a builder of its kind (a copy, owned by the
/// child); a list, an optional or a variant of these, element by element; a value as nanobind casts
/// it. Bound after bind_data<T>.
template<typename T, typename C>
    requires HasFields<builder<T, C>>
nb::class_<builder<T, C>> bind_builder(nb::module_& m)
{
    using B = builder<T, C>;
    auto cls = nb::class_<B>(m, (std::string(T::name) + "Builder").c_str());
    const auto set = []<typename F>(B& built, nb::handle value)
    {
        if (!detail::from_python(value, built.*F::member))
            throw nb::type_error((std::string("urd::python::bind_builder: ") + F::c_name + " does not take this value").c_str());
    };
    [&]<typename... Fs>(Fields<Fs...> /*fields*/)
    {
        cls.def(
            "__init__",
            [set](B* self, std::conditional_t<true, nb::handle, Fs>... values)
            {
                new (self) B();
                // `...`, Python's "unspecified", is a field not given (it stays empty); any other value, None too, is set.
                ((values.is(nb::ellipsis()) ? void() : set.template operator()<Fs>(*self, values)), ...);
            },
            (nb::arg(Fs::c_name) = nb::ellipsis())...);
        (cls.def(
             Fs::template prefixed<"set_">.data(),
             [set](B& built, nb::handle value) { set.template operator()<Fs>(built, value); },
             nb::arg(Fs::c_name)),
         ...);
    }(typename B::fields {});
    bind_functions(cls);
    cls.def(
        "view",
        [](const B& built, const C& context) { return borrowed_view<T, C, B>(&built, &context); },
        nb::arg("context"),
        nb::keep_alive<0, 1>(),
        nb::keep_alive<0, 2>());
    // The view view(context) returns (<name>BuilderView), bound with its builder: no builder without its view.
    bind_view<borrowed_view<T, C, B>>(m);
    return cls;
}

/// Binds the view View under a name of its tag (std::string(T::name), T its value_type) that says what it reads and how it holds
/// it: <name> for the view of a stored record (index_view: interned), <name>DataView for a view of a record of its own
/// (data<T>), <name>BuilderView for a view of a builder<T, C>; borrowed unmarked, Owned<...> for a view that owns its
/// record, Shared<...> for one that shares it (so that the views of one record bound in one module have their own
/// names). The one way a view is bound, whether it
/// reads a stored record (data<T>), a record a context hands out in another layout (a value with the record's fields) or a builder (builder<T, C>):
/// <field>() for each field of its record, compared and hashed by its identity, written with fmt (a view needs its fmt::formatter). A view that names its
/// index (index_view: index() gives its key, an urd::key<T> or a key of its own such as a row's) also gives index() and converts to that key wherever one is
/// expected, also in lists and optionals; a view that is a sequence itself (a random access range) is one in Python (add_sequence); the key is bound first (T's
/// index by bind_index<T>, a key that is a value by bind_data of its tag). A view that holds its record (RecordView) gives clone(), an owned view of a copy of
/// it; an owned or a shared view converts to the borrowed view of its record wherever that is expected, as in C++.
template<typename View>
    requires HasFields<record_of<View>>
void bind_view(nb::module_& m)
{
    using T = typename View::value_type;
    const auto form = std::string(urd::Builder<record_of<View>>                                                              ? "BuilderView" :
                                  (detail::borrows_record<View> || detail::owns_record<View> || detail::shares_record<View>) ? "DataView" :
                                                                                                                               "");
    const auto holding = std::string(detail::owns_record<View> ? "Owned" : detail::shares_record<View> ? "Shared" : "");
    const auto name = holding + std::string(T::name) + form;
    auto view = nb::class_<View>(m, name.c_str());
    bind_field_getters(view);
    bind_functions(view);
    // Its context, referred to, not copied: what a view is read through (a repository, a builder) is reached the same
    // way from every view, with no getter of its own.
    view.def("context", &View::context, nb::rv_policy::reference_internal);
    add_comparison(view);
    add_hash(view);
    add_print(view);
    if constexpr (std::ranges::random_access_range<const View> && std::ranges::sized_range<const View>)
        add_sequence(view);
    if constexpr (RecordView<View>)
    {
        using C = view_context_t<View>;
        using Borrowed = borrowed_view<T, C, record_of<View>>;
        using Owned = owning_view<T, C, record_of<View>>;
        using Shared = shared_view<T, C, record_of<View>>;
        // As in C++: a view kept as an owned view of a clone of its record (urd::clone), and an owned or a shared view
        // lent as the borrowed view of its record, registered by whichever of the two is bound second.
        view.def("clone", [](const View& v) { return Owned(urd::clone(urd::record(v)), &v.context()); });
        // nanobind converts a bound type through the target's constructor from it: the borrowed view keeps the view it
        // borrows from, and so that view's context, alive. The two compare equal where they read the same record, as in C++.
        const auto lend = []<typename From>()
        {
            auto borrowed = nb::borrow<nb::class_<Borrowed>>(nb::type<Borrowed>());
            borrowed.def("__init__", [](Borrowed* self, const From& from) { new (self) Borrowed(from); }, nb::keep_alive<1, 2>());
            borrowed.def("__eq__", [](const Borrowed& a, const From& b) { return a == Borrowed(b); }, nb::is_operator());
            nb::borrow<nb::class_<From>>(nb::type<From>()).def("__eq__", [](const From& a, const Borrowed& b) { return Borrowed(a) == b; }, nb::is_operator());
            nb::implicitly_convertible<From, Borrowed>();
            // A stub names no implicit conversion: there the view is declared a subclass of the borrowed one, so that a type
            // checker takes it wherever the borrowed one is expected (stubgen reads a class's declaration, nb::sig, here).
            nb::type<From>().attr("__nb_signature__") =
                nb::str("class {}({}.{})").format(nb::type<From>().attr("__name__"), borrowed.attr("__module__"), borrowed.attr("__name__"));
        };
        if constexpr (detail::borrows_record<View>)
        {
            if (nb::type<Owned>().is_valid())
                lend.template operator()<Owned>();
            if (nb::type<Shared>().is_valid())
                lend.template operator()<Shared>();
        }
        else if (nb::type<Borrowed>().is_valid())
            lend.template operator()<View>();
    }
    if constexpr (urd::Indexed<View>)
    {
        using Handle = std::remove_cvref_t<decltype(std::declval<const View&>().index())>;
        view.def("index", &View::index);
        const auto index_type = nb::type<Handle>();
        if (!index_type.is_valid())
            throw std::logic_error("urd::python::bind_view: " + name
                                   + " names its index: bind its index first (bind_index<T>, or bind_data of its key's tag).");
        nb::borrow<nb::class_<Handle>>(index_type).def("__init__", [](Handle* self, const View& v) { new (self) Handle(v.index()); });
        nb::implicitly_convertible<View, Handle>();
    }
    // A child in Python is the view of the form it holds, so a builder's view gives its index as urd::child_view does (ValueError
    // where it is not interned). In C++ it has no index(), by which an interned view is told (urd::Indexed).
    else if constexpr (urd::Builder<record_of<View>> && urd::detail::HoldsWholeKey<record_of<View>>)
        view.def("index", [](const View& v) { return urd::detail::interned_index(urd::detail::view_access::record(v)); });
}

/// Binds a record of T read through C, the one way a stored record is bound: its key (<Name>Index or <Name>Key:
/// bind_index), its record (<Name>Data: bind_data), its builder (<Name>Builder: bind_builder) and its interned view
/// (<Name>: bind_view of index_view<T, C>), in that order.
template<typename T, typename C>
void bind_record(nb::module_& m)
{
    urd::python::bind_index<T>(m);
    urd::python::bind_data<T>(m);
    urd::python::bind_builder<T, C>(m);
    urd::python::bind_view<index_view<T, C>>(m);
}

/// Binds a kind of no record read through C (a builder only: no key, no record, no interned view), the one way such a
/// kind is bound: its builder (<Name>Builder: bind_builder) and its builder's views, borrowed (<Name>BuilderView) and
/// owned (Owned<Name>BuilderView: a builder kept beyond what lent it), in that order.
template<typename T, typename C>
void bind_builder_kind(nb::module_& m)
{
    urd::python::bind_builder<T, C>(m);
    urd::python::bind_view<owning_view<T, C, builder<T, C>>>(m);
}

/// Binds the views of a record of T a builder's child is read as where it is not interned (its builder's, <Name>BuilderView,
/// is bind_builder's): its data's (<Name>DataView), borrowed; and the data's view(context), its data view through
/// `context` (keeping the data and the context alive), as a builder's view(context) gives its builder view.
/// After bind_record<T, C>: the data (<Name>Data) is bound there without a context, which only C names here, and the
/// data view it returns is bound here first.
template<typename T, typename C>
void bind_data_views(nb::module_& m)
{
    urd::python::bind_view<borrowed_view<T, C>>(m);
    const auto record_type = nb::type<data<T>>();
    if (!record_type.is_valid())
        throw std::logic_error("urd::python::bind_data_views: " + std::string(T::name) + "Data is not bound: bind the record first (bind_record<T, C>).");
    nb::borrow<nb::class_<data<T>>>(record_type)
        .def(
            "view",
            [](const data<T>& record, const C& context) { return borrowed_view<T, C>(&record, &context); },
            nb::arg("context"),
            nb::keep_alive<0, 1>(),
            nb::keep_alive<0, 2>());
}

}  // namespace urd::python
