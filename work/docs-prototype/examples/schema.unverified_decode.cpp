#include <cbor/schema.hpp>
#include <print>

struct sensor {
    std::uint32_t id;
    std::string name;
    std::vector<std::string> places;
};

CBOR_DEFINE_TYPE(sensor, 40100);

int main()
{
    // This program writes the message itself, so it trusts it.
    const sensor boiler{7, "boiler", {"cellar", "house 3"}};
    std::vector<std::byte> message;
    cbor::schema::encode(message, boiler);

    sensor read;
    const auto result = cbor::schema::unverified_decode(message, read);
    if (result)
        std::println("{}: {} stands in the {}", read.id, read.name, read.places[0]);
    else
        std::println("error {} at byte {}", std::to_underlying(result.ec), result.offset);
}
