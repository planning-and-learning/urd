# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only
"""An index bound with urd::python::bind_index (urd/python/bindings.hpp): its value, none, comparison, hash and repr."""

import importlib.util
import sys

spec = importlib.util.spec_from_file_location("urd_bindings_test", sys.argv[1])
assert spec is not None
assert spec.loader is not None
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)

three = m.AtomIndex(3)
assert three.value == 3
assert int(three) == 3
assert [0, 1, 2, 3][three] == 3
assert not three.is_none()
assert m.AtomIndex().is_none()
assert m.AtomIndex().value == m.AtomIndex.none_value
assert three == m.AtomIndex(3)
assert three != m.AtomIndex(4)
assert m.AtomIndex(2) < three <= m.AtomIndex(3)
assert m.AtomIndex(4) > three >= m.AtomIndex(3)
assert hash(three) == hash(m.AtomIndex(3))
assert len({three, m.AtomIndex(3), m.AtomIndex(4)}) == 2
assert repr(three) == "AtomIndex(3)"
sys.stdout.write("PASSED\n")

# bind_data: TermIndex and TermData (from its fields, each read and written, compared); bind_view: Term (its view).
data = m.TermData(2, [4, 5], None)
assert data.arity == 2
assert data.objects == [4, 5]
data.objects = [6]
assert data.objects == [6]
assert m.TermData(2, [4, 5], None) == m.TermData(2, [4, 5], None)
assert m.TermData(2, [4, 5], None) != m.TermData(3, [4, 5], None)
term = m.term(0)
assert term.index() == m.TermIndex(0)
assert term.arity() == 2
assert len(term) == len(term.objects())
assert list(term) == term.objects()
assert term[0] == term.objects()[0]
assert term[-1] == term.objects()[-1]
for outside in (len(term), -len(term) - 1):
    try:
        term[outside]
    except IndexError:
        continue
    raise AssertionError(outside)
assert term.objects() == [4, 5]
assert term == m.term(0)
assert hash(term) == hash(m.term(0))
assert term.arity_plus_one() == 3
assert not term.is_empty()
assert term.has_more_objects_than(0)
assert not term.has_more_objects_than(count=99)  # by keyword: urd::arg
assert term.flags() == [True, False]
# A view converts to its index wherever an index is expected: TermIndex(view), and the Data __init__'s index fields.
assert m.TermIndex(term) == m.TermIndex(0)
assert str(term) == repr(term) == "Term(\n    arity=2\n    objects=[\n        4\n        5\n    ]\n    weight=none\n)"
assert str(m.TermData(1, [], 3)) == "Term(\n    arity=1\n    objects=[]\n    weight=3\n)"
# An optional field takes None and a value alike.
assert m.TermData(2, [], 7).weight == 7 and m.TermData(2, [], None).weight is None
# bind_view of a builder's view: the same getters, compared and hashed by the builder; no index until it is interned.
builder = m.term_builder()
try:
    builder.index()
except ValueError:
    pass
else:
    raise AssertionError("a builder that is not interned has no index")
assert builder.arity() == 1
assert builder.objects() == [9]
assert builder.weight() is None
assert builder == m.term_builder()
assert hash(builder) == hash(m.term_builder())
assert str(builder) == "Term(\n    arity=1\n    objects=[\n        9\n    ]\n    weight=none\n)"
assert type(builder) is m.TermBuilderView
assert m.pair_name() == "PairTermPairAtomTerm"
# A child from Python: a builder or its view is copied into a builder, an index is its key; a record is neither (it is
# only in a store), and nothing else converts.
assert m.term_child_alternative(m.term_builder()) == 1
assert m.term_child_alternative(m.TermData(1, [], 3)) == -1
assert m.term_child_alternative(m.TermIndex(0)) == 0
assert m.term_child_alternative("not a term") == -1
# A view that owns its record is bound beside the record's other views, under its own name.
owned = m.term_owned()
assert type(owned) is m.OwnedTermDataView and m.Term is not m.OwnedTermDataView
assert owned.arity() == 3
# A value: a record with no index (data<Point>), bound with bind_data: from its fields, each read and written, compared,
# written by urd's formatter.
point = m.PointData(1, 2)
assert (point.x, point.y) == (1, 2)
point.y = 3
assert point == m.PointData(1, 3) and point != m.PointData(1, 2)
assert str(point) == "Point(\n    x=1\n    y=3\n)"

# bind_builder: the builder itself, set from its record's form without a context, changed by its listed mutators, read
# through view(context); its __init__ takes each field by name, every one optional.
built = m.TermBuilder()
built.set_arity(2)
built.set_objects([7])
built.set_weight(3)
built.add_object(object=8)
context = m.context()
read = built.view(context)
assert type(read) is m.TermBuilderView
assert read.arity() == 2
assert read.objects() == [7, 8]
assert read.weight() == 3
# A parameter a function writes into, a list Python passes as a copy, is returned: alone where it is the only value,
# after the function's result otherwise.
assert read.append_objects_to(taken=[1]) == [1, 7, 8]
assert read.split_objects(at=8, low=[], high=[0]) == (True, [7], [0, 8])
assert m.TermBuilder().view(context).split_objects(at=0, low=[], high=[]) == (False, [], [])
# bind_data_views: a record read through view(context), its borrowed data view, as a builder's is.
data_view = m.TermData(2, [4, 5], None).view(context)
assert type(data_view) is m.TermDataView
assert data_view.arity() == 2
assert data_view.objects() == [4, 5]
made = m.TermBuilder(arity=4, objects=[1, 2])
assert made.view(context).arity() == 4
assert made.view(context).objects() == [1, 2]
assert made.view(context).weight() is None
assert m.TermBuilder(weight=None).view(context).weight() is None  # None is an optional's empty value
try:
    m.TermBuilder(arity=None)
except TypeError:
    pass
else:
    raise AssertionError("None is no value of a field that is not optional")
try:
    built.set_arity("two")
except TypeError:
    pass
else:
    raise AssertionError("a field takes only what its built form holds")
