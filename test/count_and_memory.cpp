#include <cbor/schema.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <list>
#include <map>
#include <memory>
#include <new>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace
{

// An allocator that refuses a block larger than a limit. The rule of the owner: a count in the input reserves
// only what the bytes left can hold, so a short input must not make the library ask for a large block. A decode
// starts from T{}, so the allocator holds no state.
inline constexpr std::size_t largest_block_in_bytes = 64 * 1024;
template <class T> struct allocator_with_a_limit {
    using value_type = T;
    allocator_with_a_limit() = default;
    template <class U> allocator_with_a_limit(const allocator_with_a_limit<U> &) noexcept {}
    T *allocate(std::size_t count)
    {
        if (count > largest_block_in_bytes / sizeof(T))
            throw std::bad_alloc{};
        return std::allocator<T>{}.allocate(count);
    }
    void deallocate(T *memory, std::size_t count) noexcept { std::allocator<T>{}.deallocate(memory, count); }
    template <class U> bool operator==(const allocator_with_a_limit<U> &) const noexcept { return true; }
};

// Large in memory and short on the wire: the member that takes the memory is a std::optional, which may be
// absent, so the least item of a record is its map head, the key "id" and one byte of the number.
struct record {
    std::uint64_t id = 0;
    std::optional<std::array<std::uint64_t, 64>> spare;
    bool operator==(const record &) const = default;
};
using records_with_a_limit = std::vector<record, allocator_with_a_limit<record>>;

template <class T> std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> bytes;
    cbor::structs::encode(bytes, value);
    return bytes;
}

// In cbor::schema each element of a vector of dynamic elements takes an entry of the jump table and its own
// bytes. A text with no content takes five bytes; a struct of three texts takes far more, so a list of empty
// texts claims more structs than its bytes hold. Both structs name one tag, so the schema reads one as the other.
struct three_texts {
    std::string first;
    std::string second;
    std::string third;
};
struct list_of_texts {
    std::vector<std::string> items;
};
struct list_of_three_texts {
    std::vector<three_texts, allocator_with_a_limit<three_texts>> items;
};

// An array of n items of one byte each: a count that one byte for each element holds, and the least record
// does not.
const std::size_t count_of_the_claim = 10000;
std::vector<std::byte> claim_of_many_records() { return encoded(std::vector<std::string>(count_of_the_claim)); }

}
CBOR_DEFINE_TYPE_MEMBERS(three_texts, 3901);
CBOR_DEFINE_TYPE_MEMBERS(list_of_texts, 3902);
CBOR_DEFINE_TYPE_MEMBERS(list_of_three_texts, 3902);

TEST_CASE("a count of structs in cbor::schema that the bytes left do not hold reserves no structs")
{
    std::vector<std::byte> claim;
    cbor::schema::encode(claim, list_of_texts{std::vector<std::string>(count_of_the_claim)});
    REQUIRE(count_of_the_claim * sizeof(three_texts) > largest_block_in_bytes);
    list_of_three_texts checked;
    list_of_three_texts trusted;
    cbor::decode_result of_the_check{};
    cbor::decode_result of_the_trust{};
    CHECK_NOTHROW(of_the_check = cbor::schema::decode(claim, checked));
    CHECK_NOTHROW(of_the_trust = cbor::schema::unverified_decode(claim, trusted));
    CHECK(of_the_check.ec == cbor::errc::unexpected_end);
    CHECK(of_the_trust.ec == cbor::errc::unexpected_end);
}

// Before the rule, a vector of records reserved count times the size of a record for count bytes of input: the
// read of this input reserved more than 500 bytes for each byte. The read must refuse the count before it
// reserves, and report the error where it reported it before: at the first element that is no record.
TEST_CASE("a count of records that the bytes left do not hold reserves no records")
{
    const std::vector<std::byte> claim = claim_of_many_records();
    REQUIRE(count_of_the_claim * sizeof(record) > largest_block_in_bytes);
    records_with_a_limit read;
    cbor::decode_result r{};
    CHECK_NOTHROW(r = cbor::structs::decode(claim, read));
    CHECK(r.ec == cbor::errc::incorrect_type);
    CHECK(r.offset == claim.size() - count_of_the_claim * encoded(std::string{}).size());
}

TEST_CASE("a count of pairs that the bytes left do not hold is refused for each container")
{
    const std::vector<std::byte> claim = claim_of_many_records();
    std::deque<record> as_a_deque;
    CHECK(cbor::structs::decode(claim, as_a_deque).ec == cbor::errc::incorrect_type);
    std::list<record> as_a_list;
    CHECK(cbor::structs::decode(claim, as_a_list).ec == cbor::errc::incorrect_type);
    std::map<std::uint64_t, record> as_a_map;
    const auto of_the_map = cbor::structs::decode(encoded(std::map<std::uint64_t, std::string>{{1, ""}, {2, ""}}), as_a_map);
    CHECK(of_the_map.ec == cbor::errc::incorrect_type);
}

// The least size is a lower bound: an input of items that each take exactly the least size is read whole.
TEST_CASE("items of the least size on the wire are read")
{
    const std::size_t count = 1000;
    const std::vector<record> records(count);
    std::vector<record> read;
    REQUIRE(cbor::structs::decode(encoded(records), read));
    CHECK(read == records);

    const std::vector<std::chrono::sys_seconds> times(count);
    std::vector<std::chrono::sys_seconds> times_read;
    REQUIRE(cbor::structs::decode(encoded(times), times_read));
    CHECK(times_read == times);

    const std::vector<std::chrono::year_month_day> days(count, std::chrono::sys_days{});
    std::vector<std::chrono::year_month_day> days_read;
    REQUIRE(cbor::structs::decode(encoded(days), days_read));
    CHECK(days_read == days);

    const std::vector<std::optional<record>> nothing(count);
    std::vector<std::optional<record>> nothing_read;
    REQUIRE(cbor::structs::decode(encoded(nothing), nothing_read));
    CHECK(nothing_read == nothing);

    const std::vector<std::array<std::byte, 4>> blocks(count);
    std::vector<std::array<std::byte, 4>> blocks_read;
    REQUIRE(cbor::structs::decode(encoded(blocks), blocks_read));
    CHECK(blocks_read == blocks);

    const std::map<std::uint64_t, record> pairs{{0, {}}, {1, {}}};
    std::map<std::uint64_t, record> pairs_read;
    REQUIRE(cbor::structs::decode(encoded(pairs), pairs_read));
    CHECK(pairs_read == pairs);

    const std::set<std::string> texts{"", "a"};
    std::set<std::string> texts_read;
    REQUIRE(cbor::structs::decode(encoded(texts), texts_read));
    CHECK(texts_read == texts);
}
