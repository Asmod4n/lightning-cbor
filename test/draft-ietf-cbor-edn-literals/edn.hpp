// The checks of cbor::diagnose that every chapter of the draft uses.
#ifndef TEST_EDN_HPP
#define TEST_EDN_HPP

#include "ways.hpp"

#include <cbor/edn.hpp>

#include <source_location>
#include <string>
#include <string_view>

namespace edn
{

using cbor::errc;
using ways::bytes;
using ways::encoded;

// The text goes behind what stands there, and the bytes behind the item do not change it.
inline void is_written_as(const bytes &item, std::string_view expected,
                          std::source_location row = std::source_location::current())
{
    INFO("the row at line ", row.line());
    std::string text = "before ";
    const auto r = cbor::diagnose(text, item);
    CHECK(r.ec == errc{});
    CHECK(r.offset == item.size());
    CHECK(text == "before " + std::string{expected});
    std::string in_a_sequence;
    const auto first = cbor::diagnose(in_a_sequence, ways::joined(item, item));
    CHECK(first.offset == item.size());
    CHECK(in_a_sequence == expected);
}

// After an error the text is what it was, so half an item reaches no log.
inline void is_refused(const bytes &item, errc code, std::size_t place,
                       std::source_location row = std::source_location::current())
{
    INFO("the row at line ", row.line());
    std::string text = "before";
    const auto r = cbor::diagnose(text, item);
    CHECK(r.ec == code);
    CHECK(r.offset == place);
    CHECK(text == "before");
}

} // namespace edn

#endif
