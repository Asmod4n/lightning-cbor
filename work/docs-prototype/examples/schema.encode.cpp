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
    std::println("{} bytes", message.size());
}
