Hints
=====

*Leaving out a tag you need makes the program slower by a constant factor; a hint never changes a guarantee.*

How the Store is used. A hint only reorders the containers tried, so the Store has the same interface and the same
guarantees with it or without it; each must be backed by a benchmark (:doc:`/BENCHMARKS`).

.. urd-group:: hints

.. urd-category:: general

   A few elements: picks compact containers, never changes a guarantee. Must be backed by a benchmark.

.. urd-category:: any_branching

   A row with ``structural_sharing`` is stored as a tree whose nodes are shared between rows. ``tree_arity<N>`` sets how
   many children a node has, a power of two up to 256; without it, 4. A row that differs from another at one value stores
   one new node per level: more children give fewer levels and lookups, but larger nodes.
