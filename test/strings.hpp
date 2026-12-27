// Texts, byte strings and characters. A row is a value and its bytes, or an item and the error of the type
// that cannot hold it.
#pragma once
#include "ways.hpp"

#include <limits>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace
{

using cbor::errc;
using ways::bytes;
using ways::encoded;
using ways::every_way;
using ways::every_way_but_replace;
using ways::every_way_of_structs;
using ways::holds_at_compile_time;
using ways::schema_message;
using ways::schema_refuses;
using ways::structs_read;
using ways::structs_refuse;

constexpr std::string_view a_long_text = "a text that is longer than a small string holds";

} // namespace
