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
    const sensor boiler{7, "boiler", {"cellar", "house 3"}};
    std::vector<std::byte> message;
    cbor::schema::encode(message, boiler);

    const std::uint32_t id{8};
    const auto replaced = cbor::schema::replace_at_path<"$.id", sensor>(message, id);
    if (!replaced)
        std::println("error {} at byte {}", std::to_underlying(replaced.ec), replaced.offset);

    sensor read;
    const auto result = cbor::schema::decode(message, read);
    if (result)
        std::println("{} has the id {}", read.name, read.id);
}
