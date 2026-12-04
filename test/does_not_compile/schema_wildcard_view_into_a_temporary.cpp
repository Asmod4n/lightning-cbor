// A walk of cbor::schema gives a text as a view into the input, and the function may keep it. A temporary
// that owns its bytes must not compile as that input; a named input must.
#include <cbor/schema.hpp>

#include <string>
#include <string_view>
#include <vector>

struct row {
    static constexpr cbor::tag tag{2001};
    std::vector<std::string> names;
};

std::vector<std::byte> make_bytes();

std::size_t use()
{
    std::size_t size = 0;
#ifdef WRONG_USE
    auto r = cbor::schema::at_path<row, "$.names[*]">(make_bytes(), [&](std::string_view name) { size += name.size(); });
#else
    const std::vector<std::byte> named = make_bytes();
    auto r = cbor::schema::at_path<row, "$.names[*]">(named, [&](std::string_view name) { size += name.size(); });
#endif
    return r ? size : 0;
}
