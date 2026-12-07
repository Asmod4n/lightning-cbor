#include <cbor/schema.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <string>
#include <vector>

namespace
{

// An allocator that gives memory a counted number of times and then throws std::bad_alloc. A program with a
// bound on its memory has such an allocator, and an encode into its std::vector meets the throw at any growth.
template <class T> struct allocator_that_stops {
    using value_type = T;
    std::size_t *allocations_left;
    explicit allocator_that_stops(std::size_t &left) noexcept : allocations_left{&left} {}
    template <class U> allocator_that_stops(const allocator_that_stops<U> &other) noexcept : allocations_left{other.allocations_left} {}
    T *allocate(std::size_t count)
    {
        if (*allocations_left == 0)
            throw std::bad_alloc{};
        --*allocations_left;
        return std::allocator<T>{}.allocate(count);
    }
    void deallocate(T *memory, std::size_t count) noexcept { std::allocator<T>{}.deallocate(memory, count); }
    template <class U> bool operator==(const allocator_that_stops<U> &other) const noexcept
    {
        return allocations_left == other.allocations_left;
    }
};

using bytes_that_stop = std::vector<std::byte, allocator_that_stops<std::byte>>;

struct report {
    std::uint32_t id;
    std::vector<std::string> lines;
};

// The lines are longer than one block of the sink and there are many of them, so the encode grows the
// destination several times.

}
CBOR_DEFINE_TYPE_MEMBERS(report, 2001);
namespace
{

report a_report_of_many_blocks()
{
    const std::size_t count_of_lines = 40;
    const std::size_t length_of_a_line = 300;
    return {7, std::vector<std::string>(count_of_lines, std::string(length_of_a_line, 'x'))};
}

// Runs the encode with each count of allocations from none upward, until one count is enough. Each run that
// the allocator stops must throw std::bad_alloc and leave the destination with the bytes that it held.
template <class Encode> std::size_t count_of_runs_that_the_allocator_stopped(Encode encode)
{
    const std::size_t more_than_any_encode_needs = 1000;
    for (std::size_t allowed = 0; allowed < more_than_any_encode_needs; ++allowed) {
        std::size_t for_the_first_item = more_than_any_encode_needs;
        bytes_that_stop destination{allocator_that_stops<std::byte>{for_the_first_item}};
        cbor::structs::encode(destination, std::uint32_t{70000});
        const std::vector<std::byte> before{destination.begin(), destination.end()};
        for_the_first_item = allowed;
        try {
            encode(destination);
            CHECK(destination.size() > before.size());
            return allowed;
        } catch (const std::bad_alloc &) {
            CHECK(std::vector<std::byte>{destination.begin(), destination.end()} == before);
        }
    }
    FAIL("the encode never ended");
    return 0;
}

}

TEST_CASE("cbor::structs::encode leaves a std::vector as it was when its allocator throws at any growth")
{
    const report value = a_report_of_many_blocks();
    const std::size_t stopped =
        count_of_runs_that_the_allocator_stopped([&](bytes_that_stop &destination) { cbor::structs::encode(destination, value); });
    // The test proves nothing when the first run already ends: at least two growths must have been stopped,
    // one before any byte of the item was written and one after.
    CHECK(stopped >= 2);
}

TEST_CASE("cbor::schema::encode leaves a std::vector as it was when its allocator throws at any growth")
{
    const report value = a_report_of_many_blocks();
    const std::size_t stopped =
        count_of_runs_that_the_allocator_stopped([&](bytes_that_stop &destination) { cbor::schema::encode(destination, value); });
    CHECK(stopped >= 1);
}
