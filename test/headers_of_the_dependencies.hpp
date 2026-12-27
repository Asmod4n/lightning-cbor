// The precompiled header of the tests. It holds what the library and the tests take from elsewhere and nothing of the
// library, so a change of the library does not build it again.
#ifndef CBOR_TEST_HEADERS_OF_THE_DEPENDENCIES_HPP
#define CBOR_TEST_HEADERS_OF_THE_DEPENDENCIES_HPP

#include <doctest/doctest.h>
#if defined(__cpp_impl_reflection)
#include <meta>
#else
#include <boost/pfr.hpp>
#endif

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <chrono>
#include <cmath>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <numeric>
#include <optional>
#include <ranges>
#include <set>
#include <source_location>
#include <span>
#include <stdexcept>
#if __has_include(<stdfloat>)
#include <stdfloat>
#endif
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#endif
