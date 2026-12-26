#include "containers.hpp"

namespace
{

// The table of a container of dynamic elements: the head of a pair, the count, an entry of five bytes for
// each element, a tag if the container has one, and the count again before the elements. `value` has three
// elements, and the first one of `shorter` is one byte shorter, so the entries behind it have other offsets.
template <class T>
void a_wrong_table_is_refused(const T &value, const T &shorter, std::size_t size_of_a_tag = 0)
{
    const bytes message = schema_message(value);
    const bytes of_the_shorter = schema_message(shorter);
    const bytes of_true = encoded(true);
    const std::size_t place = ways::place_in_the_struct<T>;
    const std::size_t place_of_the_second_entry = place + 1 + 5 + 5;
    const std::size_t place_of_the_second_count = place + 1 + 5 + 3 * 5 + size_of_a_tag;
    const auto entry = std::span{of_the_shorter}.subspan(place_of_the_second_entry, 5);
    schema_refuses<T>(changed(message, place, of_true), errc::incorrect_type, place);
    schema_refuses<T>(changed(message, place + 1, of_true), errc::incorrect_type, place + 1);
    schema_refuses<T>(changed(message, place_of_the_second_entry, bytes(entry.begin(), entry.end())),
                      errc::incorrect_type, place_of_the_second_entry, errc::incorrect_type);
    schema_refuses<T>(changed(message, place_of_the_second_entry, of_true), errc::incorrect_type,
                      place_of_the_second_entry);
    schema_refuses<T>(changed(message, place_of_the_second_count + 4, of_true), errc::incorrect_type,
                      place_of_the_second_count);
}

} // namespace

TEST_CASE("cbor::schema refuses a table of offsets that is wrong")
{
    a_wrong_table_is_refused<texts>({"xx", "y", "z"}, {"x", "y", "z"});
    a_wrong_table_is_refused<std::deque<std::string>>({"xx", "y", "z"}, {"x", "y", "z"});
    a_wrong_table_is_refused<std::array<std::string, 3>>({"xx", "y", "z"}, {"x", "y", "z"});
    a_wrong_table_is_refused<std::map<std::string, std::uint16_t>>({{"aa", 1}, {"b", 2}, {"c", 3}},
                                                                   {{"a", 1}, {"b", 2}, {"c", 3}});
    a_wrong_table_is_refused<std::set<std::string>>({"aa", "b", "c"}, {"a", "b", "c"}, 3);

    // The type of a std::array states the count, so the unverified read refuses another one too.
    using three = std::array<std::string, 3>;
    using two = std::array<std::string, 2>;
    const std::size_t place = ways::place_in_the_struct<two>;
    schema_refuses<two>(schema_message(three{"a", "b", "c"}), errc::incorrect_type, place,
                        errc::incorrect_type);
    schema_refuses<std::array<point, 2>>(schema_message(std::array<point, 3>{}), errc::incorrect_type, 6);
}
