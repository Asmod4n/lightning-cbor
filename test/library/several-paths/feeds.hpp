#pragma once
#include "paths.hpp"

namespace
{

struct author {
    std::string name;
    std::map<std::string, std::int32_t> counts;
};
struct post {
    std::string text;
    author user;
    std::optional<std::string> lang;
    std::uint32_t likes;
};
struct feed {
    std::string title;
    std::vector<post> posts;
    std::map<std::int32_t, std::string> by_number;
    std::uint64_t id;
};

inline bytes a_feed()
{
    return encoded(feed{"a title",
                        {{"first", {"Ann", {{"a", -1}, {"b", 70000}}}, "en", 10},
                         {"second", {"Bob", {{"a", 2}}}, std::nullopt, 20},
                         {"third", {"Cy", {{"a", 3}}}, "ja", 30}},
                        {{-3, "minus three"}, {1, "one"}},
                        505874924095815700ULL});
}

// The message with one changed bit, for each bit, and each cut of the message.
template <class Check> void for_every_changed_bit_and_every_cut(const bytes &whole, const Check &check)
{
    constexpr unsigned bits_of_a_byte = 8;
    for (std::size_t at = 0; at < whole.size(); ++at) {
        check(the_first(at, whole));
        for (unsigned bit = 0; bit < bits_of_a_byte; ++bit) {
            bytes changed = whole;
            changed[at] ^= std::byte{static_cast<unsigned char>(1U << bit)};
            check(changed);
        }
    }
}

} // namespace
