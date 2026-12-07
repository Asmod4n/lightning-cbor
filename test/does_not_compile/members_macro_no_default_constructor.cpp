// decode sets its destination to T{} after an error, so a class that decode fills has a default constructor.
// encode needs none.
#include <cbor/structs.hpp>

#include <cstdint>
#include <vector>

class record
{
    std::uint8_t own = 0;
    CBOR_DEFINE_TYPE_INTRUSIVE(record, own)

  public:
    explicit record(std::uint8_t value) : own{value} {}
};

bool use(std::vector<std::byte> &encoded, record &value)
{
    cbor::structs::encode(encoded, value);
#ifdef WRONG_USE
    const auto result = cbor::structs::decode(encoded, value);
    return result.ec == cbor::errc{};
#else
    return true;
#endif
}
