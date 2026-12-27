#include "paths.hpp"

namespace
{

struct numbers_by_name {
    std::map<std::string, int> o;
    std::tuple<int, int> a;
};

} // namespace

TEST_CASE("a wildcard and a slice select the elements that RFC 9535 states")
{
    // Section 2.3.4.3, Table 9, and the rules of section 2.3.4.2: a negative bound counts from the end, a
    // bound outside of the array is its nearest bound, and a step of 0 selects nothing.
    const bytes letters = encoded(texts{"a", "b", "c", "d", "e", "f", "g"});
    CHECK(selects<"$[1:3]">(letters, {"b", "c"}));
    CHECK(selects<"$[5:]">(letters, {"f", "g"}));
    CHECK(selects<"$[1:5:2]">(letters, {"b", "d"}));
    CHECK(selects<"$[:]">(letters, {"a", "b", "c", "d", "e", "f", "g"}));
    CHECK(selects<"$[ ::3 ]">(letters, {"a", "d", "g"}));
    CHECK(selects<"$[-2:]">(letters, {"f", "g"}));
    CHECK(selects<"$[:-5]">(letters, {"a", "b"}));
    CHECK(selects<"$[-100:2]">(letters, {"a", "b"}));
    CHECK(selects<"$[5:100]">(letters, {"f", "g"}));
    CHECK(selects<"$[1:9007199254740991:9007199254740991]">(letters, {"b"}));
    CHECK(selects<"$[1:5:0]">(letters, {}));
    CHECK(selects<"$[4:2]">(letters, {}));
    CHECK(selects<"$[9:]">(letters, {}));
    CHECK(selects<"$[*]">(encoded(texts{}), {}));

    // Section 2.3.2.3, Table 6: $.a[*] gives 5 and 3. This library selects no members of a map, so $[*] is an
    // error.
    const bytes table_6 = encoded(numbers_by_name{{{"j", 1}, {"k", 2}}, {5, 3}});
    std::vector<int> numbers;
    const auto add = [&](int number) { numbers.push_back(number); };
    CHECK(at_path<"$.a[*]">(table_6, add));
    CHECK(at_path<"$.a.*">(table_6, add));
    CHECK(numbers == std::vector<int>{5, 3, 5, 3});
    CHECK(at_path<"$[*]">(table_6, add).ec == errc::incorrect_type);
    CHECK(at_path<"$.o[*]">(table_6, add).ec == errc::incorrect_type);
    // A name on an array is an item that is not there; a name on a number is an item of another kind.
    CHECK(at_path<"$.a.b[*]">(table_6, add).ec == errc::path_not_found);
    CHECK(at_path<"$.o.j.b[*]">(table_6, add).ec == errc::incorrect_type);
    CHECK(numbers.size() == 4);

    // A vector with no bytes holds no data item. Its data() is a null pointer, which a cursor must not take
    // for an error that was reported already.
    CHECK(at_path<"$[*]">(bytes{}, add).ec == errc::unexpected_end);
    CHECK(at_path<"$[1:3]">(bytes{}, add).ec == errc::unexpected_end);
    CHECK(at_path<"$[*][*]">(bytes{}, add).ec == errc::unexpected_end);
    CHECK(at_path<"$.a[*]">(bytes{}, add).ec == errc::unexpected_end);
    CHECK(numbers.size() == 4);
}
