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

    std::string second;
    const auto found = cbor::schema::unverified_at_path<"$.places[1]", sensor>(message, second);
    if (found)
        std::println("{}", second);
    else
        std::println("error {} at byte {}", std::to_underlying(found.ec), found.offset);
}
