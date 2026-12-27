#include "containers.hpp"

#include <memory_resource>
#include <tuple>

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

namespace
{

// The default resource gives no memory while an object of this type lives. So a block that the library takes
// past the resource of the caller is a std::bad_alloc.
class only_the_resource_of_the_caller_gives_memory
{
  public:
    only_the_resource_of_the_caller_gives_memory() = default;
    only_the_resource_of_the_caller_gives_memory(const only_the_resource_of_the_caller_gives_memory &) =
        delete;
    ~only_the_resource_of_the_caller_gives_memory() { std::pmr::set_default_resource(before); }

  private:
    std::pmr::memory_resource *before = std::pmr::set_default_resource(std::pmr::null_memory_resource());
};

struct memory_with_a_limit {
    explicit memory_with_a_limit(std::size_t limit)
        : block(limit), resource{block.data(), block.size(), std::pmr::null_memory_resource()}
    {
    }
    std::vector<std::byte> block;
    std::pmr::monotonic_buffer_resource resource;
};

constexpr std::size_t enough_memory = 65536;
// A std::deque of libstdc++ takes 576 bytes at its construction.
constexpr std::size_t little_memory = 640;
const std::string a_text_on_the_heap(200, 'a');
const std::string another_text_on_the_heap(200, 'b');

// The whole message is read with the memory of the caller, a limit is a std::bad_alloc, and a message that is
// cut is an error and no std::bad_alloc.
template <class Value, class Read>
void only_the_memory_of_the_caller_is_used(const bytes &message, const Value &expected, const Read &read)
{
    const bytes cut = ways::the_first(message.size() - 1, message);
    const only_the_resource_of_the_caller_gives_memory guard;
    memory_with_a_limit enough{enough_memory};
    auto value = std::make_obj_using_allocator<Value>(std::pmr::polymorphic_allocator<>{&enough.resource});
    const cbor::decode_result whole = read(message, value);
    CHECK(whole);
    CHECK(value == expected);
    const cbor::decode_result of_the_cut = read(cut, value);
    CHECK(of_the_cut.ec == errc::unexpected_end);
    memory_with_a_limit little{little_memory};
    auto small = std::make_obj_using_allocator<Value>(std::pmr::polymorphic_allocator<>{&little.resource});
    CHECK_THROWS_AS(std::ignore = read(message, small), std::bad_alloc);
}

template <class Value> void structs_use_only_the_memory_of_the_caller(const Value &value)
{
    only_the_memory_of_the_caller_is_used(encoded(value), value, [](const bytes &message, Value &read) {
        return cbor::structs::decode(message, read);
    });
    only_the_memory_of_the_caller_is_used(
        encoded(std::tuple<Value>{value}), value,
        [](const bytes &message, Value &read) { return cbor::structs::at_path<"$[0]">(message, read); });
}

struct room {
    std::pmr::string name;
    std::pmr::set<std::pmr::string> guests;
    std::pmr::map<std::pmr::string, std::pmr::vector<std::uint32_t>> numbers;
    bool operator==(const room &) const = default;
};

room room_in(std::pmr::memory_resource &memory)
{
    return {std::pmr::string{&memory}, std::pmr::set<std::pmr::string>{&memory},
            std::pmr::map<std::pmr::string, std::pmr::vector<std::uint32_t>>{&memory}};
}

} // namespace
CBOR_DEFINE_TYPE(room, 2105);

TEST_CASE("a container takes memory only from the memory resource of the caller")
{
    const std::pmr::string first{a_text_on_the_heap};
    const std::pmr::string second{another_text_on_the_heap};
    structs_use_only_the_memory_of_the_caller(std::pmr::string(2000, 'a'));
    structs_use_only_the_memory_of_the_caller(std::pmr::vector<std::uint32_t>(500, 7));
    structs_use_only_the_memory_of_the_caller(
        std::pmr::vector<std::pmr::string>{first, second, first, second});
    structs_use_only_the_memory_of_the_caller(std::pmr::list<std::pmr::string>{first, second, first, second});
    structs_use_only_the_memory_of_the_caller(
        std::pmr::deque<std::pmr::string>{first, second, first, second});
    structs_use_only_the_memory_of_the_caller(std::pmr::set<std::pmr::string>{first, second, first + second});
    structs_use_only_the_memory_of_the_caller(
        std::pmr::unordered_set<std::pmr::string>{first, second, first + second});
    structs_use_only_the_memory_of_the_caller(
        std::pmr::map<std::pmr::string, std::pmr::string>{{first, second}, {second, first}});
    structs_use_only_the_memory_of_the_caller(
        std::pmr::unordered_map<std::pmr::string, std::pmr::string>{{first, second}, {second, first}});
}

TEST_CASE("a struct takes memory only from the memory resource of its members")
{
    const std::pmr::string first{a_text_on_the_heap};
    const std::pmr::string second{another_text_on_the_heap};
    const room written{first, {first, second}, {{first, {1, 2, 3}}, {second, {4, 5, 6}}}};
    const auto each_message = [&](const bytes &message, const auto &read) {
        const bytes cut = ways::the_first(message.size() - 1, message);
        const only_the_resource_of_the_caller_gives_memory guard;
        memory_with_a_limit enough{enough_memory};
        room value = room_in(enough.resource);
        CHECK(read(message, value).ec == errc{});
        CHECK(value == written);
        CHECK(read(cut, value).ec == errc::unexpected_end);
        memory_with_a_limit little{little_memory};
        room small = room_in(little.resource);
        CHECK_THROWS_AS(std::ignore = read(message, small), std::bad_alloc);
    };
    each_message(encoded(written),
                 [](const bytes &message, room &value) { return cbor::structs::decode(message, value); });
    const bytes record = ways::encoded_by_schema(written);
    each_message(record,
                 [](const bytes &message, room &value) { return cbor::schema::decode(message, value); });
    each_message(record, [](const bytes &message, room &value) {
        return cbor::schema::unverified_decode(message, value);
    });
}
