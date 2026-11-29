Children of a record
====================

.. cpp:namespace:: urd

``urd/elements/children.hpp`` walks the handles a record holds: its children, every ``index<U>`` with ``U`` in a
type list ``Types``, found in its cista members directly, in (nested) flat vectors, as a variant's alternative, in an
optional or a pair, or in a nested record. ``U`` may be the record's own type ``T``: only a direct member of type
``index<T>``, the record's own handle, is no child. An index of a type not in ``Types`` is neither handed out nor
walked into.

.. cpp:function:: template<typename Types, typename T, typename R, typename C, typename F> void for_each_child(const R& record, const C& context, F f)

   Calls ``f(context.view(child))`` for each child, in member order.

.. cpp:function:: template<typename Types, typename T, typename R, typename C, typename F> R map_children(R record, const C& context, F f)

   The record with each child ``c`` replaced by ``to_stored(f(context.view(c)))``: ``f`` returns an index of ``c``'s
   type or a view of one. A variant keeps its alternative.

.. cpp:function:: template<typename Types, typename T, typename R, typename C, typename F> R map_variant_children(R record, const C& context, F f)

   ``map_children``, but each ``flat_variant`` slot not inside another variant (whatever its alternatives) is
   replaced whole, by ``to_stored(f(resolve(slot, context)))``: ``f`` gets the ``std::variant`` of the slot's
   alternatives resolved and may return another alternative (a ``not`` becoming an ``or``), as a view, an index or
   the variant. The walk does not enter a slot: the children inside it are ``f``'s to map. Children outside variants
   are replaced as ``map_children`` replaces them, so ``f`` takes both views and resolved variants (an overload set,
   or a generic callback).

A builder's children are its :cpp:type:`child` members, found in the same shapes as std's containers and builders
held in place hold them.

.. cpp:function:: template<typename T, BuilderOf<T> B, typename F> data<T>& map_children(B& source, data<T>& scratch, F f)

   The record of a builder, written into ``scratch`` (a reused record: its buffers kept, its own handle as it is):
   each field in step with the builder's, each child replaced by the index ``f`` gives it (``f`` returns an index, an
   ``index_view``, or the ``(view or index, created)`` pair a repository's insert returns), a builder held in place
   as its record, std's containers as the flat ones, a value as it is. One template over the source's constness:
   ``source`` is a builder read (``const``) or written into, and ``f`` takes each child's form as the source holds it,
   so that an insert or a lookup of a builder written into gives each of its built children (at any depth) its key
   and what a lookup does not write of it back.

.. cpp:function:: template<LookedUpByFields T, BuilderOf<T> B, typename F> data<T>& map_lookup_children(B& source, data<T>& scratch, F f)

   ``map_children`` of the fields a lookup by identity writes, the other fields of ``scratch`` emptied (their buffers
   kept): those that identify the record (``data<T>``'s identifying members) and those the known parts of its key are
   read from (:cpp:func:`key_members_of`: a row's relation, which selects its slot). A child of another field (a
   state's derived atoms) is not looked up.

.. cpp:concept:: template<typename T> LookedUpByFields

   A record of ``T`` is looked up by fields: its identifying members and its key members are each a field's member,
   and together they hold every known part of its key (a member of type ``key<P>`` for each part ``P`` but the last).
   A record whose key reads a member neither identifying nor declared (a row without its relation declared) is not:
   the known parts are checked by type, as which member ``key()`` reads is its body's.

.. cpp:function:: template<typename T, BuilderOf<T> B, typename Insert> decltype(auto) insert(B& built, data<T>& scratch, Insert&& insert)

   Interns a builder: its record written into ``scratch`` (``map_children``), each child as the key ``insert`` gives
   it (so built children first), then ``insert(scratch)``, whose result it returns. ``insert`` is the caller's: it
   takes every form a child holds, of every kind the builder holds: an interned child's ``index_view`` (its key, where
   the repository interned into holds it; else the record interned there from the view, or an error), a built child's
   builder (interned again, with a scratch record of its own) and a record not interned yet (inserted into the
   repository that holds its kind; a library canonicalizes there). It returns the key, the inserted record's index, its
   ``index_view``, or the ``(view or index, created)`` pair (:cpp:func:`inserted_index`).
