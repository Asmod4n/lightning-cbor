// A path into a std::tuple passes the elements before its index. This version passes an element whose size
// is fixed or stands in its head. A std::vector of texts is no such element, so a path behind it must not
// compile; a path to the std::vector itself must.
#include <cbor/schema.hpp>

#include <string>
#include <tuple>
#include <vector>

struct record {
    std::tuple<std::vector<std::string>, std::uint16_t> both;
};

bool use(const std::vector<std::byte> &encoded)
{
#ifdef WRONG_USE
    std::uint16_t value = 0;
    auto r = cbor::schema::path_at<record, "$.both[1]">(encoded, value);
#else
    std::vector<std::string> value;
    auto r = cbor::schema::path_at<record, "$.both[0]">(encoded, value);
#endif
    return !r;
}
