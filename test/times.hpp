// Points in time, durations and dates: tag 1 of RFC 8949, tag 100 of RFC 8943 and the tags 1001 and 1002 of
// RFC 9581. A row is a value and its bytes, or an item that a peer sends and what the type makes of it.
#pragma once
#include "ways.hpp"

#include <chrono>
#include <cmath>
#include <limits>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>

namespace
{

using namespace std::chrono;
using cbor::errc;
using ways::bytes;
using ways::changed;
using ways::encoded;
using ways::every_way;
using ways::every_way_of_structs;
using ways::holds_at_compile_time;
using ways::joined;
using ways::schema_message;
using ways::schema_refuses;
using ways::structs_read;
using ways::structs_refuse;
using int64_limits = std::numeric_limits<std::int64_t>;

constexpr year_month_day first_day{year{1970} / month{1} / day{1}};
constexpr sys_seconds seven{seconds{7}};

// The tag head of T as the library writes it, and then an item of another type.
bytes under_tag_1(const auto &content)
{
    return joined(ways::the_first(1, encoded(sys_seconds{})), encoded(content));
}
bytes under_tag_100(const auto &content)
{
    return joined(ways::the_first(2, encoded(first_day)), encoded(content));
}

} // namespace
