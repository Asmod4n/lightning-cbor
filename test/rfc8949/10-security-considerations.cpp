#include "containers.hpp"

namespace
{

// An allocator that refuses a block of more bytes than the limit. A count in the input must reserve only what
// the bytes left can hold, so a short input asks for no large block.
template <class T, std::size_t Limit> struct allocator_with_a_limit {
    using value_type = T;
    template <class U> struct rebind {
        using other = allocator_with_a_limit<U, Limit>;
    };
    allocator_with_a_limit() = default;
    template <class U> allocator_with_a_limit(const allocator_with_a_limit<U, Limit> &) noexcept {}
    T *allocate(std::size_t count)
    {
        if (count > Limit / sizeof(T))
            throw std::bad_alloc{};
        return std::allocator<T>{}.allocate(count);
    }
    void deallocate(T *memory, std::size_t count) noexcept { std::allocator<T>{}.deallocate(memory, count); }
    template <class U> bool operator==(const allocator_with_a_limit<U, Limit> &) const noexcept
    {
        return true;
    }
};
template <class T> using limited_vector = std::vector<T, allocator_with_a_limit<T, 65536>>;
template <class T> using list_with_no_memory = std::list<T, allocator_with_a_limit<T, 0>>;

template <class T> void the_first_half_reserves_nothing(const std::vector<T> &value)
{
    const bytes item = encoded(value);
    const bytes message = schema_message(value);
    const bytes half_of_the_message = ways::the_first(message.size() / 2, message);
    const bytes half_of_the_item = ways::the_first(item.size() / 2, item);
    limited_vector<T> vector;
    CHECK(cbor::structs::decode(half_of_the_item, vector).ec == errc::unexpected_end);
    // Only the table of offsets and the typed array show that the bytes end before the first element is read.
    ways::holds_before_a_text<list_with_no_memory<T>> list{};
    CHECK(cbor::schema::decode(half_of_the_message, list).ec == errc::unexpected_end);
    CHECK(cbor::schema::unverified_decode(half_of_the_message, list).ec == errc::unexpected_end);
}

} // namespace

TEST_CASE("a count that claims more elements than the bytes hold reserves no memory")
{
    the_first_half_reserves_nothing(std::vector<std::uint16_t>(5000));
    the_first_half_reserves_nothing(std::vector<point>(5000));
    the_first_half_reserves_nothing(texts(5000));
    // Ten thousand items of one byte are too short for as many records, and the first one is no record.
    const std::size_t count = 10000;
    const bytes claim = encoded(texts(count));
    limited_vector<record> records;
    const auto r = cbor::structs::decode(claim, records);
    CHECK(r.ec == errc::incorrect_type);
    CHECK(r.offset == claim.size() - count);
    // In cbor::schema the least item of three_texts is longer than an empty text.
    const bytes message = schema_message(texts(count));
    ways::holds_before_a_text<limited_vector<three_texts>> list{};
    CHECK(cbor::schema::decode(message, list).ec == errc::unexpected_end);
    CHECK(cbor::schema::unverified_decode(message, list).ec == errc::unexpected_end);
    // A map and an array that claim 70000 items, behind the key of a map that is passed or before three of
    // the items.
    std::map<std::string, std::uint8_t> pairs;
    for (std::size_t i = 0; i < 70000; ++i)
        pairs.emplace(std::to_string(i), std::uint8_t{1});
    structs_refuse<std::map<std::string, std::uint8_t>>(ways::the_first(15, encoded(pairs)),
                                                        errc::unexpected_end, 15, {{"before", 1}});
    structs_refuse<texts>(ways::the_first(11, encoded(texts(70000, "a"))), errc::unexpected_end, 11,
                          {"before"});
}
