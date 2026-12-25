// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// Sets: say what the data is and how it is used; urd picks the container.

#include "show.hpp"
#include "urd/repr/maps/flat_map.hpp"
#include "urd/repr/maps/ordered_map.hpp"
#include "urd/repr/maps/postings.hpp"
#include "urd/repr/maps/std_map.hpp"
#include "urd/repr/maps/unordered_flat_map.hpp"
#include "urd/repr/values/flat_set.hpp"
#include "urd/repr/values/indexed.hpp"
#include "urd/repr/values/std_set.hpp"
#include "urd/repr/values/unordered_flat_set.hpp"
#include "urd/repr/wrappers/recycling.hpp"
#include "urd/store.hpp"

#include <iostream>

using urd::Set;

int main()
{
    std::cout << "Sets of ints:\n";
    example::show<Set<int>>("Set<int>                                 a set, nothing more asked");
    example::show<Set<int, urd::sorted>>("Set<int, sorted>                         iterated in order");
    example::show<Set<int, urd::sorted, urd::frozen>>("Set<int, sorted, frozen>                 built once, then only read");
    example::show<Set<int, urd::small>>("Set<int, small>                          a few elements");
    example::show<Set<int, urd::stable_refs>>("Set<int, stable_refs>                    references to elements stay valid");
    example::show<Set<int, urd::retains>>("Set<int, retains>                        cleared and refilled, no allocation");

    // The same interface as the standard containers, limited to what was asked for.
    auto goals = Set<int, urd::sorted> { 7, 3, 9 };
    goals.insert(5);
    std::cout << "\ngoals in order:";
    for (const int goal : goals)
        std::cout << ' ' << goal;
    std::cout << "\nfirst goal >= 6: " << *goals.lower_bound(6) << '\n';  // offered because sorted was asked

    const auto constants = Set<int, urd::frozen> { 3, 5, 11 };
    std::cout << "5 is a constant: " << std::boolalpha << constants.contains(5) << '\n';
    // constants.insert(4);  // does not compile: frozen
}
