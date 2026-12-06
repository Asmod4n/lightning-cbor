// replace_at_path overwrites the bytes of a member with a value of exactly its type. Nanoseconds in the place
// of milliseconds would write another key and a fraction of another unit, so that must not compile.
#include <cbor/schema.hpp>

#include <chrono>
#include <vector>

struct record {
    static constexpr cbor::tag tag{2001};
    std::chrono::milliseconds lap;
};

cbor::decode_result use(std::vector<std::byte> &encoded)
{
#ifdef WRONG_USE
    return cbor::schema::replace_at_path<record, "$.lap">(encoded, std::chrono::nanoseconds{1});
#else
    return cbor::schema::replace_at_path<record, "$.lap">(encoded, std::chrono::milliseconds{1});
#endif
}
