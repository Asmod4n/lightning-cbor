#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

// A class that is no aggregate names the public members that go to the wire in a cbor::describe_members, which
// CBOR_DEFINE_TYPE_MEMBERS writes. A description gives the class its tag, so each twin aggregate names the same
// tag. The cases prove that such a class is read and written as the aggregate with
// the same members is, in every place a struct stands, and that a member outside the description is not touched.
namespace described
{

class person
{
    int cache = 5;

  public:
    std::uint32_t id = 0;
    std::string name;
    std::optional<std::string> town;
    person() = default;
    person(std::uint32_t id_of_the_person, std::string name_of_the_person, int cached)
        : cache{cached}, id{id_of_the_person}, name{std::move(name_of_the_person)}
    {
    }
    int cached() const { return cache; }
};

// The aggregate with the members that the description of person names.
struct person_as_an_aggregate {
    std::uint32_t id;
    std::string name;
    std::optional<std::string> town;
};

// The description names the members in another order than the class: the keys of a struct are sorted, so the
// item is the same.
struct described_in_another_order {
    std::uint32_t id = 7;
    std::string name = "Ada";
    std::optional<std::string> town;
    described_in_another_order() {}
};

// An aggregate needs the tag number only: the library finds its members.
struct tagged_point {
    std::uint16_t x;
    std::uint16_t y;
    bool operator==(const tagged_point &) const = default;
};
struct point_with_the_tag_inside {
    std::uint16_t x;
    std::uint16_t y;
};

// A class for cbor::schema: the list has another order than the class, and one member stands outside it.
class reading
{
  public:
    std::uint64_t first = 0;
    std::uint64_t kept_by_the_class = 77;
    std::uint64_t second = 0;
    reading() = default;
    reading(std::uint64_t one, std::uint64_t two) : first{one}, second{two} {}
};
struct reading_as_an_aggregate {
    std::uint64_t second;
    std::uint64_t first;
};
struct readings {
    std::vector<reading> all;
};

struct base {
    int of_the_base = 3;
};
struct with_a_base : base {
    std::uint8_t own = 0;
};
struct only_own {
    std::uint8_t own;
};

// An aggregate may have a description: it then says which members go to the wire.
struct aggregate_with_a_description {
    std::uint8_t shown;
    std::uint8_t hidden;
};
struct only_shown {
    std::uint8_t shown;
};

// The description names the tag of the class, as the second argument of the macro.
struct with_a_tag_in_its_description {
    std::uint8_t number = 0;
    with_a_tag_in_its_description() = default;
    explicit with_a_tag_in_its_description(std::uint8_t value) : number{value} {}
};
struct aggregate_with_a_tag {
    std::uint8_t number;
};

struct only_number {
    std::uint8_t number;
};

struct group {
    std::string title;
    std::vector<person> people;
    std::optional<person> lead;
};

struct with_a_view {
    std::string_view text;
    with_a_view() {}
};

// A class template: one use of the macro describes one instance, and a partial specialisation written by hand
// describes every instance.
template <class T> struct box {
    T inside{};
    box() = default;
    explicit box(T value) : inside{std::move(value)} {}
};
template <class T> struct crate {
    T inside{};
    crate() = default;
    explicit crate(T value) : inside{std::move(value)} {}
};
template <class T> struct aggregate_box {
    T inside;
};

// The form by hand gives each member a name of its own choice.
struct renamed {
    std::uint8_t first = 0;
    renamed() = default;
    explicit renamed(std::uint8_t value) : first{value} {}
};
struct with_the_other_name {
    std::uint8_t erste;
};

// The members of person with a text where the number stands.
struct with_a_text_as_id {
    std::string id;
    std::string name;
};
struct with_a_text {
    std::string text;
};

template <class T> std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> out;
    cbor::structs::encode(out, value);
    return out;
}

}
CBOR_DEFINE_TYPE_MEMBERS(described::person_as_an_aggregate, 2001);
CBOR_DEFINE_TYPE_MEMBERS(described::point_with_the_tag_inside, 2001);
CBOR_DEFINE_TYPE_MEMBERS(described::reading_as_an_aggregate, 2001);
CBOR_DEFINE_TYPE_MEMBERS(described::readings, 2002);
CBOR_DEFINE_TYPE_MEMBERS(described::only_own, 2001);
CBOR_DEFINE_TYPE_MEMBERS(described::only_shown, 2001);
CBOR_DEFINE_TYPE_MEMBERS(described::aggregate_with_a_tag, 2001);
template <class T> struct cbor::describe_members<described::aggregate_box<T>> {
    static constexpr std::uint64_t tag_number{2001};
};
CBOR_DEFINE_TYPE_MEMBERS(described::with_the_other_name, 2001);
CBOR_DEFINE_TYPE_MEMBERS(described::with_a_text_as_id, 2001);
CBOR_DEFINE_TYPE_MEMBERS(described::with_a_text, 2001);

CBOR_DEFINE_TYPE_MEMBERS(described::person, 2001, id, name, town);
CBOR_DEFINE_TYPE_MEMBERS(described::described_in_another_order, 2001, town, name, id);
CBOR_DEFINE_TYPE_MEMBERS(described::tagged_point, 2001);
CBOR_DEFINE_TYPE_MEMBERS(described::reading, 2001, second, first);
CBOR_DEFINE_TYPE_MEMBERS(described::with_a_base, 2001, own);
CBOR_DEFINE_TYPE_MEMBERS(described::aggregate_with_a_description, 2001, shown);
CBOR_DEFINE_TYPE_MEMBERS(described::with_a_tag_in_its_description, 2001, number);
CBOR_DEFINE_TYPE_MEMBERS(described::with_a_view, 2001, text);
CBOR_DEFINE_TYPE_MEMBERS(described::box<std::uint8_t>, 2001, inside);
template <class T> struct cbor::describe_members<described::crate<T>> {
    static constexpr std::uint64_t tag_number{2001};
    static constexpr std::tuple pointers{&described::crate<T>::inside};
    static constexpr std::array<std::string_view, 1> names{"inside"};
};
template <> struct cbor::describe_members<described::renamed> {
    static constexpr std::uint64_t tag_number{2001};
    static constexpr std::tuple pointers{&described::renamed::first};
    static constexpr std::array<std::string_view, 1> names{"erste"};
};

using namespace described;

TEST_CASE("a described class is written as the aggregate with those members")
{
    CHECK(encoded(person{7, "Ada", 1}) == encoded(person_as_an_aggregate{7, "Ada", std::nullopt}));
    CHECK(encoded(described_in_another_order{}) == encoded(person_as_an_aggregate{7, "Ada", std::nullopt}));
    CHECK(encoded(tagged_point{3, 4}) == encoded(point_with_the_tag_inside{3, 4}));
    CHECK(encoded(with_a_base{}) == encoded(only_own{0}));
    CHECK(encoded(aggregate_with_a_description{1, 2}) == encoded(only_shown{1}));
    CHECK(encoded(with_a_tag_in_its_description{4}) == encoded(aggregate_with_a_tag{4}));
    CHECK(encoded(box<std::uint8_t>{3}) == encoded(aggregate_box<std::uint8_t>{3}));
    CHECK(encoded(crate<std::string>{"s"}) == encoded(aggregate_box<std::string>{"s"}));
    CHECK(encoded(crate<std::uint8_t>{3}) == encoded(aggregate_box<std::uint8_t>{3}));
    CHECK(encoded(renamed{9}) == encoded(with_the_other_name{9}));
}

TEST_CASE("a described class is read, and a member outside the description keeps its value")
{
    const std::vector<std::byte> out = encoded(person_as_an_aggregate{7, "Ada", "London"});
    person read{1, "before", 42};
    const auto result = cbor::structs::decode(out, read);
    CHECK(result.ec == cbor::errc{});
    CHECK(result.offset == out.size());
    CHECK(read.id == 7);
    CHECK(read.name == "Ada");
    CHECK(read.town == std::optional<std::string>{"London"});
    CHECK(read.cached() == 42);

    with_a_base derived;
    const auto of_the_base = cbor::structs::decode(encoded(only_own{9}), derived);
    CHECK(of_the_base.ec == cbor::errc{});
    CHECK(derived.own == 9);
    CHECK(derived.of_the_base == 3);

    aggregate_with_a_description partly{0, 8};
    const auto of_the_aggregate = cbor::structs::decode(encoded(only_shown{1}), partly);
    CHECK(of_the_aggregate.ec == cbor::errc{});
    CHECK(partly.shown == 1);
    CHECK(partly.hidden == 8);
}

TEST_CASE("a described class stands where a struct stands")
{
    const group written{"team", {person{1, "a", 0}, person{2, "b", 0}}, person{3, "c", 0}};
    const std::vector<std::byte> out = encoded(written);
    group read{};
    const auto result = cbor::structs::decode(out, read);
    CHECK(result.ec == cbor::errc{});
    CHECK(read.people.size() == 2);
    CHECK(read.people.back().name == "b");
    CHECK(read.lead.has_value());
    CHECK(read.lead->id == 3);

    with_a_tag_in_its_description tagged_from_outside;
    const auto of_the_described_tag = cbor::structs::decode(encoded(aggregate_with_a_tag{4}), tagged_from_outside);
    CHECK(of_the_described_tag.ec == cbor::errc{});
    CHECK(tagged_from_outside.number == 4);
    // An item with no tag is not the class: the tag is a part of it.
    const auto with_no_tag = cbor::structs::decode(encoded(only_number{4}), tagged_from_outside);
    CHECK(with_no_tag.ec == cbor::errc::incorrect_type);

    crate<std::string> of_a_text;
    const auto of_the_crate = cbor::structs::decode(encoded(aggregate_box<std::string>{"s"}), of_a_text);
    CHECK(of_the_crate.ec == cbor::errc{});
    CHECK(of_a_text.inside == "s");

    renamed other;
    const auto of_the_other_name = cbor::structs::decode(encoded(with_the_other_name{9}), other);
    CHECK(of_the_other_name.ec == cbor::errc{});
    CHECK(other.first == 9);
}

TEST_CASE("at_path reads into a described class and reads a member of it")
{
    const std::vector<std::byte> out = encoded(group{"team", {person{1, "a", 0}}, person{3, "c", 0}});
    person lead;
    const auto whole = cbor::at_path<"$.lead">(out, lead);
    CHECK(whole.ec == cbor::errc{});
    CHECK(lead.name == "c");
    std::string name;
    const auto one = cbor::at_path<"$.people[0].name">(out, name);
    CHECK(one.ec == cbor::errc{});
    CHECK(name == "a");
}

// The error finder walks the described members as it walks the members of an aggregate: the place of the error
// is the place of the item under the key "id", which here is a text.
TEST_CASE("an item of another type under a described member gives the error and its place")
{
    const std::vector<std::byte> out = encoded(with_a_text_as_id{"seven", "Ada"});
    person read;
    person_as_an_aggregate same{};
    const auto of_the_class = cbor::structs::decode(out, read);
    const auto of_the_aggregate = cbor::structs::decode(out, same);
    CHECK(of_the_class.ec == cbor::errc::incorrect_type);
    CHECK(of_the_class.offset == of_the_aggregate.offset);
}

TEST_CASE("a view in a described class points into the input")
{
    const std::vector<std::byte> out = encoded(with_a_text{"kept"});
    with_a_view read;
    const auto result = cbor::structs::decode(out, read);
    CHECK(result.ec == cbor::errc{});
    CHECK(read.text == "kept");
}

// cbor::schema writes the members of a described class in the order of its list, as it writes the members of an
// aggregate in the order of their declaration. Its fast paths write whole objects, so they are closed for a
// described class: the member outside the list must keep its value, alone and in a sequence long enough for the
// path that handles many elements at once.
TEST_CASE("cbor::schema reads and writes a described class member by member")
{
    std::vector<std::byte> of_the_class, of_the_aggregate;
    cbor::schema::encode(of_the_class, reading{1, 2});
    cbor::schema::encode(of_the_aggregate, reading_as_an_aggregate{2, 1});
    CHECK(of_the_class == of_the_aggregate);

    reading read;
    read.kept_by_the_class = 99;
    const auto result = cbor::schema::decode(of_the_class, read);
    CHECK(result.ec == cbor::errc{});
    CHECK(read.first == 1);
    CHECK(read.second == 2);
    CHECK(read.kept_by_the_class == 99);

    constexpr std::size_t more_than_one_vector_of_elements = 100;
    readings written;
    for (std::uint64_t i = 0; i < more_than_one_vector_of_elements; ++i)
        written.all.emplace_back(i, i + 1000);
    std::vector<std::byte> of_many;
    cbor::schema::encode(of_many, written);
    readings many;
    const auto of_the_sequence = cbor::schema::decode(of_many, many);
    CHECK(of_the_sequence.ec == cbor::errc{});
    CHECK(many.all.size() == more_than_one_vector_of_elements);
    CHECK(std::ranges::all_of(many.all, [](const reading &one) { return one.kept_by_the_class == 77; }));
    CHECK(many.all.back().first == more_than_one_vector_of_elements - 1);
    CHECK(many.all.back().second == more_than_one_vector_of_elements - 1 + 1000);

    tagged_point point{};
    std::vector<std::byte> of_the_point;
    cbor::schema::encode(of_the_point, tagged_point{3, 4});
    const auto of_the_tagged_aggregate = cbor::schema::decode(of_the_point, point);
    CHECK(of_the_tagged_aggregate.ec == cbor::errc{});
    CHECK(point == tagged_point{3, 4});
}
