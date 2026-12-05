// A view that decode fills points into the input. A function can return its bytes as a const value; that
// temporary ends with the statement, so it must not compile as the input, as a temporary that is not const does
// not. A const std::vector that lives on must compile.
#include <cbor/structs.hpp>

#include <string_view>
#include <vector>

const std::vector<std::byte> bytes_of_a_message();

cbor::decode_result use(std::string_view &view, const std::vector<std::byte> &that_lives_on)
{
#ifdef WRONG_USE
    static_cast<void>(that_lives_on);
    return cbor::structs::decode(bytes_of_a_message(), view);
#else
    return cbor::structs::decode(that_lives_on, view);
#endif
}
