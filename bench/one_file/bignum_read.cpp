// One question, in one file: how fast do three forms turn the byte string of a CBOR bignum (RFC 8949, section
// 3.4.3) of at most 16 bytes into an unsigned integer of 128 bits? Each form is its own binary (-DFORM=1, 2 or 3).
// usage: bignum_read <mixed|sixteen|nine>   It prints one line for each of nine samples: nanoseconds for each item,
// the sum of all values, and one bit. Build: g++ -std=c++23 -O2 -march=native -DFORM=1 bignum_read.cpp -o form1
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <print>
#include <random>
#include <span>
#include <string_view>
#include <vector>

using wide = unsigned __int128;
constexpr std::size_t bytes_of_a_wide = sizeof(wide);
constexpr std::size_t bytes_of_a_word = sizeof(std::uint64_t);
constexpr unsigned bits_of_a_byte = 8;
constexpr std::byte tag_of_an_unsigned_bignum{0xc2};
constexpr std::uint8_t byte_string_of_no_bytes = 0x40;
constexpr std::size_t size_of_the_two_heads = 2;

constexpr wide from_sixteen_bytes_in_network_order(std::span<const std::byte, bytes_of_a_wide> bytes)
{
    std::array<std::byte, bytes_of_a_word> high{};
    std::array<std::byte, bytes_of_a_word> low{};
    std::ranges::copy(bytes.first<bytes_of_a_word>(), high.begin());
    std::ranges::copy(bytes.last<bytes_of_a_word>(), low.begin());
    const std::uint64_t h = std::bit_cast<std::uint64_t>(high);
    const std::uint64_t l = std::bit_cast<std::uint64_t>(low);
    return (static_cast<wide>(std::endian::native == std::endian::little ? std::byteswap(h) : h) << (bytes_of_a_word * bits_of_a_byte)) |
           (std::endian::native == std::endian::little ? std::byteswap(l) : l);
}

// Form 1: one step for each byte.
inline wide byte_by_byte(std::span<const std::byte> content, std::span<const std::byte>)
{
    wide value = 0;
    for (const std::byte next : content)
        value = (value << bits_of_a_byte) | std::to_integer<std::uint8_t>(next);
    return value;
}

// Form 2: the bytes go to the end of a zeroed array of 16 bytes, then one byte swap.
inline wide copy_to_the_end_of_sixteen_bytes(std::span<const std::byte> content, std::span<const std::byte>)
{
    std::array<std::byte, bytes_of_a_wide> all{};
    std::ranges::copy(content, std::span{all}.last(content.size()).begin());
    return from_sixteen_bytes_in_network_order(all);
}

// Form 3: where 16 bytes stand from the start of the content, they are loaded as one piece and the bytes behind
// the content are shifted out; near the end of the input, form 2.
inline wide load_sixteen_bytes_and_shift(std::span<const std::byte> content, std::span<const std::byte> from_the_content)
{
    if (from_the_content.size() < bytes_of_a_wide || content.empty()) [[unlikely]]
        return copy_to_the_end_of_sixteen_bytes(content, from_the_content);
    const wide loaded = from_sixteen_bytes_in_network_order(from_the_content.first<bytes_of_a_wide>());
    return loaded >> ((bytes_of_a_wide - content.size()) * bits_of_a_byte);
}

int main(int, char **argv)
{
    const std::string_view lengths{argv[1]};
    std::mt19937_64 random{3141592653};
    const std::size_t count_of_items = 100000;
    std::vector<std::byte> input;
    for (std::size_t made = 0; made < count_of_items; ++made) {
        const std::size_t n = lengths == "sixteen" ? 16 : lengths == "nine" ? 9 : std::uniform_int_distribution<std::size_t>{1, 16}(random);
        input.push_back(tag_of_an_unsigned_bignum);
        input.push_back(static_cast<std::byte>(byte_string_of_no_bytes + n));
        for (std::size_t at = 0; at < n; ++at)
            input.push_back(static_cast<std::byte>(random() >> 56));
    }
    const auto one_pass = [&] {
        wide sum = 0;
        std::span<const std::byte> rest{input};
        while (!rest.empty()) {
            const std::size_t n = std::to_integer<std::uint8_t>(rest[1]) - byte_string_of_no_bytes;
            const std::span<const std::byte> from_the_content = rest.subspan(size_of_the_two_heads);
            const std::span<const std::byte> content = from_the_content.first(n);
#if FORM == 1
            sum ^= byte_by_byte(content, from_the_content);
#elif FORM == 2
            sum ^= copy_to_the_end_of_sixteen_bytes(content, from_the_content);
#else
            sum ^= load_sixteen_bytes_and_shift(content, from_the_content);
#endif
            rest = from_the_content.subspan(n);
        }
        return sum;
    };
    const wide expected = one_pass();
    using clock = std::chrono::steady_clock;
    const std::chrono::milliseconds time_of_a_sample{50};
    const int count_of_samples = 9;
    for (int sample = 0; sample < count_of_samples + 1; ++sample) {
        std::uint64_t passes = 0;
        wide all = 0;
        const auto start = clock::now();
        auto now = start;
        do {
            all ^= one_pass();
            ++passes;
            now = clock::now();
        } while (now - start < time_of_a_sample);
        if (sample > 0)
            std::println("{:.3f} {:016x}{:016x} {}", std::chrono::duration<double, std::nano>(now - start).count() / static_cast<double>(passes) / static_cast<double>(count_of_items),
                         static_cast<std::uint64_t>(expected >> 64), static_cast<std::uint64_t>(expected), static_cast<std::uint64_t>(all & 1));
    }
}
