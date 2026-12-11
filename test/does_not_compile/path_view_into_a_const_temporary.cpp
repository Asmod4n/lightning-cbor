// A view that at_path fills points into the input. A const temporary that owns its bytes must not compile as
// that input; a const std::vector that lives on must.
#include <cbor/path.hpp>

#include <string_view>
#include <vector>

const std::vector<std::byte> bytes_of_a_message();

cbor::decode_result use(std::string_view &view, const std::vector<std::byte> &that_lives_on)
{
#ifdef WRONG_USE
    static_cast<void>(that_lives_on);
    return cbor::structs::at_path<"$[0]">(bytes_of_a_message(), view);
#else
    return cbor::structs::at_path<"$[0]">(that_lives_on, view);
#endif
}
