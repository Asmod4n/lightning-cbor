// A protected member is not public, so a description must not name one. The compiler refuses the pointer to it.
#include <cbor/structs.hpp>

#include <array>
#include <cstdint>
#include <string_view>
#include <tuple>
#include <vector>

class record
{
  protected:
    std::uint8_t hidden = 0;

  public:
    std::uint8_t own = 0;
};
#ifdef WRONG_USE
CBOR_DEFINE_TYPE_MEMBERS(record, cbor::tag{2001}, own, hidden);
#else
CBOR_DEFINE_TYPE_MEMBERS(record, cbor::tag{2001}, own);
#endif

void use(std::vector<std::byte> &encoded)
{
    cbor::structs::encode(encoded, record{});
}
