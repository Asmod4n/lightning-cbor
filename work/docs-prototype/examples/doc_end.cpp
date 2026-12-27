#include <cbor/doc_end.hpp>
#include <cbor/structs.hpp>
#include <print>

struct sensor {
    std::uint32_t id;
    std::string name;
    std::vector<std::string> places;
};

int main()
{
    std::vector<std::byte> message;
    cbor::structs::encode(message, sensor{7, "boiler", {"cellar"}});
    cbor::structs::encode(message, sensor{8, "pump", {}});

    const auto first = cbor::doc_end(message);
    if (first)
        std::println("the first item ends at byte {} of {}", first.offset, message.size());
}
