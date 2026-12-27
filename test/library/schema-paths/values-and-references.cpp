#include "lots.hpp"

namespace
{

template <class T> void a_walk_by_value_and_by_reference_give_the_same(const std::vector<T> &values)
{
    const bytes message = ways::schema_message(values);
    CHECK(walks<"$.item[*]", holder<T>>(message, ways::place_in_the_struct<std::vector<T>>, values));
    for (std::size_t at = 0; at < message.size(); ++at) {
        const bytes wrong = changed(message, at, {message[at] ^ std::byte{0xff}});
        for (const bool is_checked : {true, false})
            CHECK(walk<"$.item[*]", holder<T>, T>(is_checked, wrong) ==
                  walk<"$.item[*]", holder<T>, const T &>(is_checked, wrong));
    }
}
std::size_t calls_of_the_function = 0;
void count_an_item(of_eight_words)
{
    ++calls_of_the_function;
}

} // namespace

TEST_CASE("a function gets the same item as a value and as a reference, for every changed byte")
{
    const std::uint64_t greatest = std::numeric_limits<std::uint64_t>::max();
    const std::int64_t least = std::numeric_limits<std::int64_t>::min();
    a_walk_by_value_and_by_reference_give_the_same<reading>(
        {{255, -128, 65535, -32768, 4294967295U, std::numeric_limits<std::int32_t>::min(), greatest, least,
          -0.0F, std::numeric_limits<double>::infinity(), true, kind::other, false},
         {1, -1, 2, -2, 3, -3, 4, -4, 1.5F, -2.25, false, kind::plain, true},
         {0, 127, 0, 32767, 0, std::numeric_limits<std::int32_t>::max(), 0,
          std::numeric_limits<std::int64_t>::max(), std::numeric_limits<float>::quiet_NaN(),
          std::numeric_limits<double>::denorm_min(), true, kind::plain, true}});
    a_walk_by_value_and_by_reference_give_the_same<small>({{1, -2, 3.5}, {greatest, -70000, -0.5}});
    a_walk_by_value_and_by_reference_give_the_same<named>({{"first", 1, 2, 3, 4}, {"", 5, 6, 7, 8}});
    const std::vector<of_eight_words> wide{{1, least, 2.5, 3, -4, true, 5, 6, 7, greatest},
                                           {8, -9, -1.25, 10, 11, true, 12, 13, 14, 15}};
    a_walk_by_value_and_by_reference_give_the_same(wide);
    std::vector<of_eight_words> by_a_generic_function;
    const bytes message = ways::schema_message(wide);
    CHECK(at_path<"$.item[*]", holder<of_eight_words>>(
        message, [&](const auto &item) { by_a_generic_function.push_back(item); }));
    CHECK(by_a_generic_function == wide);
    calls_of_the_function = 0;
    CHECK(at_path<"$.item[*]", holder<of_eight_words>>(message, count_an_item));
    CHECK(calls_of_the_function == wide.size());
}
