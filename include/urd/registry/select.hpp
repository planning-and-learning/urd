// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// How a request chooses its container: the entry the scan chooses (urd/registry/scan.hpp), then the one type its
// declaration names for the request (representation_of); and where none serves, an error. No container type is named but the one chosen, so what resolving a
// request costs the compiler in instantiations does not grow with the number of containers.

#include "urd/registry/select_detail.hpp"
#include "urd/elements/requirements.hpp"
#include "urd/registry/scan.hpp"
#include "urd/spec.hpp"
#include "urd/store/types.hpp"
#include "urd/traits.hpp"
#include "urd/type_traits_of.hpp"

#include <array>
#include <boost/mp11.hpp>
#include <cstddef>
#include <span>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

