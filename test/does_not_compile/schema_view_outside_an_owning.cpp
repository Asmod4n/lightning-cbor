// This file includes the header of cbor::schema alone. The rule for a struct with a view must hold there too, and
// not only where another header of the library stands before it.
#include <cbor/schema.hpp>

#include <string_view>
#include <vector>

struct lot {
    std::vector<std::string_view> cars;
};
CBOR_DEFINE_TYPE(lot, 2001);

std::size_t use(std::vector<std::byte> message)
{
#ifdef WRONG_USE
    lot value;
    const auto r = cbor::schema::decode(message, value);
    return r ? value.cars.size() : 0;
#else
    cbor::owning<lot> value;
    const auto r = cbor::schema::decode(std::move(message), value);
    return r ? value->cars.size() : 0;
#endif
}
