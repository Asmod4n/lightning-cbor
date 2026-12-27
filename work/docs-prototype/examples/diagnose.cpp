#include <cbor/edn.hpp>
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

    std::string text;
    const auto written = cbor::diagnose(text, message);
    if (written)
        std::println("{}", text);
    else
        std::println("error {} at byte {}", std::to_underlying(written.ec), written.offset);
}
