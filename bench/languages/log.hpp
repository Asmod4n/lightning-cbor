// The dataset "log" of the Rust serialization benchmark (github.com/djkoloski/rust_serialization_benchmark,
// commit c0c3008, MIT licence, src/datasets/log/mod.rs): 10000 lines of the log of a web server. The types and the
// ranges of the generator follow that file; the random numbers come from std::mt19937_64 and not from its
// generator, so the values differ from its values.
// std::uniform_int_distribution gives other numbers with another standard library, so one program makes the
// message and every driver reads that one file.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace bench
{

struct address_of_a_log {
    std::uint8_t x0;
    std::uint8_t x1;
    std::uint8_t x2;
    std::uint8_t x3;
};

struct log_line {
    address_of_a_log address;
    std::string identity;
    std::string userid;
    std::string date;
    std::string request;
    std::uint16_t code;
    std::uint64_t size;
};

struct log_lines {
    std::vector<log_line> logs;
};

inline constexpr std::size_t count_of_logs = 10000;
inline constexpr std::uint64_t seed_of_the_logs = 3141592653;
inline constexpr std::uint64_t bound_of_a_size = 100'000'000;

template <std::size_t N> std::string_view one_of(const std::array<std::string_view, N> &choices, std::mt19937_64 &random)
{
    return choices[std::uniform_int_distribution<std::size_t>{0, N - 1}(random)];
}

inline int between(int least, int greatest, std::mt19937_64 &random)
{
    return std::uniform_int_distribution<int>{least, greatest}(random);
}

inline log_line a_log_line(std::mt19937_64 &random)
{
    using namespace std::string_view_literals;
    static constexpr std::array userids{"-"sv, "alice"sv, "bob"sv, "carmen"sv, "david"sv, "eric"sv, "frank"sv, "george"sv, "harry"sv};
    static constexpr std::array months{"Jan"sv, "Feb"sv, "Mar"sv, "Apr"sv, "May"sv, "Jun"sv,
                                       "Jul"sv, "Aug"sv, "Sep"sv, "Oct"sv, "Nov"sv, "Dec"sv};
    static constexpr std::array timezones{"-1200"sv, "-1100"sv, "-1000"sv, "-0900"sv, "-0800"sv, "-0700"sv, "-0600"sv,
                                          "-0500"sv, "-0400"sv, "-0300"sv, "-0200"sv, "-0100"sv, "+0000"sv, "+0100"sv,
                                          "+0200"sv, "+0300"sv, "+0400"sv, "+0500"sv, "+0600"sv, "+0700"sv, "+0800"sv,
                                          "+0900"sv, "+1000"sv, "+1100"sv, "+1200"sv};
    static constexpr std::array<std::uint16_t, 63> codes{
        100, 101, 102, 103, 200, 201, 202, 203, 204, 205, 206, 207, 208, 226, 300, 301, 302, 303, 304, 305, 306,
        307, 308, 400, 401, 402, 403, 404, 405, 406, 407, 408, 409, 410, 411, 412, 413, 414, 415, 416, 417, 418,
        421, 422, 423, 424, 425, 426, 428, 429, 431, 451, 500, 501, 502, 503, 504, 505, 506, 507, 508, 510, 511};
    static constexpr std::array methods{"GET"sv, "POST"sv, "PUT"sv, "UPDATE"sv, "DELETE"sv};
    static constexpr std::array routes{"/favicon.ico"sv,       "/css/index.css"sv,  "/css/font-awsome.min.css"sv,
                                       "/img/logo-full.svg"sv, "/img/splash.jpg"sv, "/api/login"sv,
                                       "/api/logout"sv};
    static constexpr std::array protocols{"HTTP/1.0"sv, "HTTP/1.1"sv, "HTTP/2"sv, "HTTP/3"sv};
    const int greatest_byte = 255;
    const auto a_byte = [&] { return static_cast<std::uint8_t>(between(0, greatest_byte, random)); };
    std::string date = std::format("{}/{}/{}:{}:{}:{} {}", between(1, 28, random), one_of(months, random),
                                   between(1970, 2021, random), between(0, 23, random), between(0, 59, random),
                                   between(0, 59, random), one_of(timezones, random));
    std::string request = std::format("{} {} {}", one_of(methods, random), one_of(routes, random), one_of(protocols, random));
    const address_of_a_log from{a_byte(), a_byte(), a_byte(), a_byte()};
    std::string userid{one_of(userids, random)};
    const std::uint16_t code = codes[std::uniform_int_distribution<std::size_t>{0, codes.size() - 1}(random)];
    const std::uint64_t size = std::uniform_int_distribution<std::uint64_t>{0, bound_of_a_size - 1}(random);
    return {from, "-", std::move(userid), std::move(date), std::move(request), code, size};
}

inline log_lines the_logs()
{
    std::mt19937_64 random{seed_of_the_logs};
    log_lines all;
    all.logs.reserve(count_of_logs);
    for (std::size_t made = 0; made < count_of_logs; ++made)
        all.logs.push_back(a_log_line(random));
    return all;
}

}
