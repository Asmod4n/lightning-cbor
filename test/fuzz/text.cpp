// A line of a log comes from outside. This target gives libFuzzer each from_chars, and each read of a time,
// an address and a period from a message, whose tag the first byte selects. The input stands in a buffer of
// its exact size, so that AddressSanitizer sees a read past its end. A value that is read is written and read
// again.
#include <cbor/chrono.hpp>
#include <cbor/ip.hpp>
#include <cbor/structs.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <string_view>
#include <tuple>
#include <vector>

namespace
{

template <class T> void comes_back(const T &value)
{
    std::vector<std::byte> written;
    cbor::structs::encode(written, value);
    T again{};
    const cbor::decode_result read = cbor::structs::decode(written, again);
    if (!read || again != value)
        std::abort();
}

template <class T> T read_the_front_of(const std::vector<char> &input)
{
    T value{};
    const cbor::decode_result read = cbor::from_chars(std::string_view{input}, value);
    if (read.offset > input.size() || (!read && (read.offset != 0 || value != T{})))
        std::abort();
    // What was taken gives the same value where nothing follows it.
    const std::vector<char> taken(input.begin(), input.begin() + static_cast<std::ptrdiff_t>(read.offset));
    T alone{};
    const cbor::decode_result read_alone = cbor::from_chars(std::string_view{taken}, alone);
    if (read && (!read_alone || read_alone.offset != taken.size() || alone != value))
        std::abort();
    return value;
}

template <class T> void read_a_message(const std::vector<char> &input)
{
    T value{};
    const cbor::decode_result read = cbor::structs::decode(input, value);
    if (read)
        comes_back(value);
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
// libFuzzer gives a pointer and a size, as a C interface does. This is the one place where they become a
// span.
#pragma clang unsafe_buffer_usage begin
    const std::span<const std::uint8_t> given{data, size};
#pragma clang unsafe_buffer_usage end
    std::vector<char> input(size);
    std::ranges::transform(given, input.begin(), [](std::uint8_t b) { return static_cast<char>(b); });
    comes_back(read_the_front_of<cbor::ip_address>(input));
    comes_back(read_the_front_of<cbor::ip_network>(input));
    comes_back(read_the_front_of<cbor::period>(input));
    std::ignore = read_the_front_of<cbor::local_period>(input);
    std::ignore = read_the_front_of<cbor::date_time>(input).get_sys_time();
    read_a_message<cbor::ip_address>(input);
    read_a_message<cbor::ip_network>(input);
    read_a_message<cbor::period>(input);
    read_a_message<std::chrono::sys_seconds>(input);
    read_a_message<std::chrono::sys_time<std::chrono::milliseconds>>(input);
    read_a_message<std::chrono::sys_time<std::chrono::nanoseconds>>(input);
    read_a_message<std::chrono::year_month_day>(input);
    return 0;
}
