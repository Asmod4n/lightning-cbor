// The example of the README. The README shows this file, and test/install.sh builds and runs it against the
// installed library through find_package, so the example that a reader copies compiles and does what it says.
#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>

#include <array>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <memory_resource>
#include <print>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

struct sensor {
    std::uint32_t id = 0;
    std::pmr::string name;
    std::pmr::vector<double> readings;
    std::pmr::vector<std::pmr::string> places;
};

struct sample {
    std::uint32_t sensor;
    std::int64_t time;
    double value;
};
CBOR_DEFINE_TYPE(sample, 40100);

int main()
try {
    const sensor boiler{7, "boiler", {71.5, 72.25}, {"cellar", "house 3"}};
    std::vector<std::byte> written_bytes;
    cbor::structs::encode(written_bytes, boiler);
    const std::vector<std::byte> message = std::move(written_bytes);

    // The sensor that is read takes at most the bytes of this block, whatever the message says.
    constexpr std::size_t memory_limit = 4096;
    std::array<std::byte, memory_limit> block{};
    std::pmr::monotonic_buffer_resource memory{block.data(), block.size(), std::pmr::null_memory_resource()};
    sensor read{0, std::pmr::string{&memory}, std::pmr::vector<double>{&memory},
                std::pmr::vector<std::pmr::string>{&memory}};
    const auto result = cbor::structs::decode(message, read);
    if (!result) {
        std::println("no sensor: error {} at byte {}", std::to_underlying(result.ec), result.offset);
        return 1;
    }
    std::println("{} {} has {} readings", read.id, std::string_view{read.name}, read.readings.size());

    // A message that needs more than the block has is an error, and nothing takes memory past the block.
    std::pmr::vector<sensor> many{&memory};
    std::vector<std::byte> large;
    cbor::structs::encode(large, std::vector<sensor>(memory_limit, boiler));
    const auto refused = cbor::structs::decode(large, many);
    if (refused.ec != cbor::errc::not_enough_memory)
        return 1;
    std::println("the large message needs more memory than the block has");

    // The view points into the message and copies nothing, so the message is const and lives longer.
    std::string_view building;
    const auto found = cbor::structs::at_path<"$.places[1]">(message, building);
    if (!found)
        return 1;
    std::println("the sensor stands in {}", building);

    const sample written{7, 1766102400, 72.25};
    std::vector<std::byte> record;
    cbor::schema::encode(record, written);
    std::int64_t time = 0;
    const auto at = cbor::schema::at_path<"$.time", sample>(record, time);
    if (!at)
        return 1;
    std::println("the sample was taken at {}", time);
    return 0;
} catch (const std::exception &error) {
    std::fputs(error.what(), stderr);
    return 1;
}
