#include <cbor/structs.hpp>
#include <print>

struct sensor {
    std::uint32_t id;
    std::string name;
    std::vector<std::string> places;
};

int main()
{
    const sensor boiler{7, "boiler", {"cellar", "house 3"}};
    std::vector<std::byte> message;
    cbor::structs::encode(message, boiler);

    sensor read;
    const auto result = cbor::structs::decode(message, read);
    if (result)
        std::println("{}: {} stands in the {}", read.id, read.name, read.places[0]);
    else
        std::println("error {} at byte {}", std::to_underlying(result.ec), result.offset);
}
