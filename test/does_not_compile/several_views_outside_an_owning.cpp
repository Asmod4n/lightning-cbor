// One message moves into one cbor::owning, so the values of several paths are the elements of one std::tuple.
#include <cbor/path.hpp>

#include <cstdint>
#include <string_view>
#include <tuple>
#include <vector>

bool use(std::vector<std::byte> message)
{
#ifdef WRONG_USE
    std::uint64_t id = 0;
    std::string_view text;
    const auto r = cbor::structs::at_path<"$.id", "$.text">(message, id, text);
#else
    cbor::owning<std::tuple<std::uint64_t, std::string_view>> id_and_text;
    const auto r = cbor::structs::at_path<"$.id", "$.text">(std::move(message), id_and_text);
#endif
    return static_cast<bool>(r);
}
