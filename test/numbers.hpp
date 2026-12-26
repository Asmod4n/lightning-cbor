// Integers, floating-point numbers, simple values, enumerations and bignums. A row is a value and the size or
// the bytes that RFC 8949 gives for it, or an item and the error of the type that cannot hold it.
#pragma once
#include "ways.hpp"

#include <bit>
#include <cmath>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>

namespace
{

using cbor::errc;
using ways::bytes;
using ways::encoded;
using ways::every_way;
using ways::every_way_of_structs;
using ways::holds_at_compile_time;
using ways::schema_item;
using ways::schema_message;
using ways::schema_refuses;
using ways::structs_read;
using ways::structs_refuse;

template <class T> constexpr T least = std::numeric_limits<T>::lowest();
template <class T> constexpr T greatest = std::numeric_limits<T>::max();

} // namespace
