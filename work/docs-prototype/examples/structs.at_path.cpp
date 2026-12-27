#include <cbor/path.hpp>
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

    std::string second;
    const auto found = cbor::structs::at_path<"$.places[1]">(message, second);
    if (found)
        std::println("{}", second);
    else
        std::println("error {} at byte {}", std::to_underlying(found.ec), found.offset);
}
