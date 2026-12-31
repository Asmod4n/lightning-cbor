#include <cbor/edn.hpp>
#include <cbor/structs.hpp>
#include <print>
#include <string>
#include <system_error>
#include <vector>
struct sensor {
    std::uint32_t id;
    std::string name;
};
void use(const sensor &) { std::println("used"); }
void wait_for_more_bytes() { std::println("waits"); }
void show(const std::vector<std::byte> &message)
{
    sensor read;
    const auto result = cbor::structs::decode(message, read);
    if (result)
        use(read);
    else if (result.ec == cbor::errc::unexpected_end)
        wait_for_more_bytes();
    else
        std::println("{} at byte {}", std::error_code{result.ec}.message(), result.offset);
    try {
        if (!result)
            throw std::system_error{result.ec};
    } catch (const std::system_error &error) {
        std::println("caught: {}", error.what());
    }
}
int main()
{
    for (const char *text : {R"({"id": 7, "name": "boiler"})", R"({"id": "7", "name": "boiler"})"}) {
        std::vector<std::byte> message;
        if (const auto parsed = cbor::parse_edn(message, text))
            show(message);
        message.resize(3);
        show(message);
    }
}
