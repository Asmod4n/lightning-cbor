// Compiles the lines of one example with a real compiler, and prints the value of its last line.
#include <cbor/chrono.hpp>
#include <cbor/doc_end.hpp>
#include <cbor/edn.hpp>
#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>
#include <meta>
#include <print>

#include "sensor.hpp"
#ifdef HAS_A_TAG
#include "tag.hpp"
#endif

std::string shown(std::integral auto number) { return std::format("{}", number); }
std::string shown(std::chrono::local_time<std::chrono::nanoseconds> time) { return std::format("{}", time); }
std::string shown(const std::string &text) { return std::format("{:?}", text); }
std::string shown(const std::vector<std::byte> &message) { return std::format("{} bytes", message.size()); }
std::string shown(const std::vector<std::string> &texts)
{
    const std::string list = std::format("{:n}", texts);
    return "{" + list + "}";
}
std::string shown(const sensor &s)
{
    return "{" + shown(s.id) + ", " + shown(s.name) + ", " + shown(s.places) + "}";
}
std::string shown(cbor::errc ec)
{
    template for (constexpr auto e : std::define_static_array(enumerators_of(^^cbor::errc)))
        if (ec == [:e:])
            return "cbor::errc::" + std::string{identifier_of(e)};
    return "cbor::errc{}";
}
template <class R>
    requires requires(R r) { r.ec; }
std::string shown(const R &result)
{
    return (result ? "" : shown(result.ec) + " at ") + "offset " + shown(result.offset);
}

int main()
{
#include LINES
    std::println("{}", shown(
#include LAST
                           ));
}
