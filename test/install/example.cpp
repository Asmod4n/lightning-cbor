// The example of the README. The README shows this file, and test/install.sh builds and runs it against the
// installed library through find_package, so the example that a reader copies compiles and does what it says.
#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>

#include <cstdint>
#include <optional>
#include <print>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

struct sensor {
    std::uint32_t id;
    std::string name;
    std::vector<double> readings;
    std::vector<std::string> places;
    std::optional<std::string> unit;
};

struct sample {
    std::uint32_t sensor;
    std::int64_t time;
    double value;
};
CBOR_DEFINE_TYPE(sample, 40100);

int main()
{
    const sensor boiler{7, "boiler", {71.5, 72.25}, {"cellar", "house 3"}, "celsius"};
    std::vector<std::byte> message;
    cbor::structs::encode(message, boiler);

    sensor read{};
    const cbor::decode_result result = cbor::structs::decode(message, read);
    if (!result) {
        std::println("no sensor: error {} at byte {}", std::to_underlying(result.ec), result.offset);
        return 1;
    }
    std::println("{} {} has {} readings", read.id, read.name, read.readings.size());

    std::string_view building;
    const cbor::decode_result found = cbor::structs::at_path<"$.places[1]">(message, building);
    if (!found)
        return 1;
    std::println("the sensor stands in {}", building);

    const sample written{7, 1766102400, 72.25};
    std::vector<std::byte> record;
    cbor::schema::encode(record, written);
    std::int64_t time = 0;
    const cbor::decode_result at = cbor::schema::at_path<"$.time", sample>(record, time);
    if (!at)
        return 1;
    std::println("the sample was taken at {}", time);
    return 0;
}
