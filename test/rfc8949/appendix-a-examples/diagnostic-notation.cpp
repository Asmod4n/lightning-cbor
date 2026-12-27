#include "appendix_a.hpp"

#include <cbor/edn.hpp>
#include <doctest/doctest.h>

#include <map>
#include <string>
#include <string_view>

// The left column of the table is the notation that diagnose writes. Four rows differ in form only: a
// character stands for itself where the RFC has an escape, and an exponent has two digits.
TEST_CASE("each example of RFC 8949 Appendix A is written in the diagnostic notation of the RFC")
{
    const std::map<std::string, std::string> written_in_another_form{
        {R"("\u00fc")", "\"\u00fc\""},
        {R"("\u6c34")", "\"\u6c34\""},
        {R"("\ud800\udd51")", "\"\U00010151\""},
        {"5.960464477539063e-8", "5.960464477539063e-08"},
#if !defined(__SIZEOF_INT128__) && !defined(WITH_GMP)
        {"18446744073709551616", "2(h'010000000000000000')"},
        {"-18446744073709551617", "3(h'010000000000000000')"},
#endif
    };
    std::size_t refused = 0;
    for (const example &row : examples_of_appendix_a()) {
        CAPTURE(row.diagnostic);
        std::string text;
        const auto r = cbor::diagnose(text, row.encoded);
        if (row.diagnostic.contains("(_") || row.diagnostic.contains("[_") || row.diagnostic.contains("{_")) {
            ++refused;
            CHECK(r.ec == cbor::errc::indefinite_length);
            CHECK(text.empty());
            continue;
        }
        CHECK(r.offset == row.encoded.size());
        const auto other = written_in_another_form.find(row.diagnostic);
        CHECK(text == (other == written_in_another_form.end() ? row.diagnostic : other->second));
    }
    CHECK(refused == 11);
}
