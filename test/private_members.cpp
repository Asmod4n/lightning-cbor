#include <cbor/path.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// A class that is no aggregate lists the members that go to the wire with CBOR_DEFINE_TYPE_INTRUSIVE. The cases
// prove that such a class is read and written as the aggregate with the same members is, in every place a struct
// stands, and that a member outside the list is not touched.
namespace
{

template <class T> std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> out;
    cbor::structs::encode(out, value);
    return out;
}

class person
{
    std::uint32_t id = 0;
    std::string name;
    std::optional<std::string> town;
    int cache = 5;
    CBOR_DEFINE_TYPE_INTRUSIVE(person, id, name, town)

  public:
    person() = default;
    person(std::uint32_t id_of_the_person, std::string name_of_the_person, int cached)
        : id{id_of_the_person}, name{std::move(name_of_the_person)}, cache{cached}
    {
    }
    int cached() const { return cache; }
    bool has_the_listed_members_of(const person &other) const
    {
        return id == other.id && name == other.name && town == other.town;
    }
};

// The aggregate with the members that person lists.
struct person_as_an_aggregate {
    std::uint32_t id;
    std::string name;
    std::optional<std::string> town;
};

// The list stands in another order than the members: the keys of a struct are sorted, so the item is the same.
class listed_in_another_order
{
    std::uint32_t id = 7;
    std::string name = "Ada";
    std::optional<std::string> town;
    CBOR_DEFINE_TYPE_INTRUSIVE(listed_in_another_order, town, name, id)
};

class with_no_member
{
    CBOR_DEFINE_TYPE_INTRUSIVE(with_no_member)
};
struct aggregate_with_no_member {
};

struct base {
    int of_the_base = 3;
};
class with_a_base : public base
{
    std::uint8_t own = 0;
    CBOR_DEFINE_TYPE_INTRUSIVE(with_a_base, own)

  public:
    with_a_base() = default;
    explicit with_a_base(std::uint8_t value) : own{value} {}
    std::uint8_t value() const { return own; }
};
struct only_own {
    std::uint8_t own;
};

// An aggregate may carry the macro: the list then says which members go to the wire.
struct aggregate_with_a_list {
    std::uint8_t shown;
    std::uint8_t hidden;
    CBOR_DEFINE_TYPE_INTRUSIVE(aggregate_with_a_list, shown)
};
struct only_shown {
    std::uint8_t shown;
};

class with_a_tag
{
    std::uint8_t number = 0;
    CBOR_DEFINE_TYPE_INTRUSIVE(with_a_tag, number)

  public:
    static constexpr cbor::tag tag{2001};
    with_a_tag() = default;
    explicit with_a_tag(std::uint8_t value) : number{value} {}
    std::uint8_t value() const { return number; }
};
struct aggregate_with_a_tag {
    static constexpr cbor::tag tag{2001};
    std::uint8_t number;
};

struct group {
    std::string title;
    std::vector<person> people;
    std::optional<person> lead;
};

class with_a_view
{
    std::string_view text;
    CBOR_DEFINE_TYPE_INTRUSIVE(with_a_view, text)

  public:
    std::string_view shown() const { return text; }
};

// The bound that the documentation of the model of the macro names: 64 members.
class with_64_members
{
    std::uint8_t m00 = 0, m01 = 1, m02 = 2, m03 = 3, m04 = 4, m05 = 5, m06 = 6, m07 = 7, m08 = 8, m09 = 9, m10 = 10,
                 m11 = 11, m12 = 12, m13 = 13, m14 = 14, m15 = 15, m16 = 16, m17 = 17, m18 = 18, m19 = 19, m20 = 20,
                 m21 = 21, m22 = 22, m23 = 23, m24 = 24, m25 = 25, m26 = 26, m27 = 27, m28 = 28, m29 = 29, m30 = 30,
                 m31 = 31, m32 = 32, m33 = 33, m34 = 34, m35 = 35, m36 = 36, m37 = 37, m38 = 38, m39 = 39, m40 = 40,
                 m41 = 41, m42 = 42, m43 = 43, m44 = 44, m45 = 45, m46 = 46, m47 = 47, m48 = 48, m49 = 49, m50 = 50,
                 m51 = 51, m52 = 52, m53 = 53, m54 = 54, m55 = 55, m56 = 56, m57 = 57, m58 = 58, m59 = 59, m60 = 60,
                 m61 = 61, m62 = 62, m63 = 63;
    CBOR_DEFINE_TYPE_INTRUSIVE(with_64_members, m00, m01, m02, m03, m04, m05, m06, m07, m08, m09, m10, m11, m12, m13,
                               m14, m15, m16, m17, m18, m19, m20, m21, m22, m23, m24, m25, m26, m27, m28, m29, m30,
                               m31, m32, m33, m34, m35, m36, m37, m38, m39, m40, m41, m42, m43, m44, m45, m46, m47,
                               m48, m49, m50, m51, m52, m53, m54, m55, m56, m57, m58, m59, m60, m61, m62, m63)
};

}

TEST_CASE("a class that lists its members is written as the aggregate with those members")
{
    CHECK(encoded(person{7, "Ada", 1}) == encoded(person_as_an_aggregate{7, "Ada", std::nullopt}));
    CHECK(encoded(listed_in_another_order{}) == encoded(person_as_an_aggregate{7, "Ada", std::nullopt}));
    CHECK(encoded(with_no_member{}) == encoded(aggregate_with_no_member{}));
    CHECK(encoded(with_a_base{9}) == encoded(only_own{9}));
    CHECK(encoded(aggregate_with_a_list{1, 2}) == encoded(only_shown{1}));
    CHECK(encoded(with_a_tag{4}) == encoded(aggregate_with_a_tag{4}));
}

TEST_CASE("a class that lists its members is read, and a member outside the list keeps its value")
{
    const std::vector<std::byte> out = encoded(person_as_an_aggregate{7, "Ada", "London"});
    person read{1, "before", 42};
    const auto result = cbor::structs::decode(out, read);
    CHECK(result.ec == cbor::errc{});
    CHECK(result.offset == out.size());
    person_as_an_aggregate same{};
    const auto as_an_aggregate = cbor::structs::decode(encoded(read), same);
    CHECK(as_an_aggregate.ec == cbor::errc{});
    CHECK(same.id == 7);
    CHECK(same.name == "Ada");
    CHECK(same.town == std::optional<std::string>{"London"});
    CHECK(read.cached() == 42);
}

TEST_CASE("a class that lists its members stands where a struct stands")
{
    const group written{"team", {person{1, "a", 0}, person{2, "b", 0}}, person{3, "c", 0}};
    const std::vector<std::byte> out = encoded(written);
    group read{};
    const auto result = cbor::structs::decode(out, read);
    CHECK(result.ec == cbor::errc{});
    CHECK(read.people.size() == 2);
    CHECK(read.people.back().has_the_listed_members_of(person{2, "b", 0}));
    CHECK(read.lead.has_value());
    CHECK(read.lead->has_the_listed_members_of(person{3, "c", 0}));

    with_a_tag tagged;
    const auto of_the_tag = cbor::structs::decode(encoded(aggregate_with_a_tag{4}), tagged);
    CHECK(of_the_tag.ec == cbor::errc{});
    CHECK(tagged.value() == 4);

    with_a_base derived;
    const auto of_the_base = cbor::structs::decode(encoded(only_own{9}), derived);
    CHECK(of_the_base.ec == cbor::errc{});
    CHECK(derived.value() == 9);
    CHECK(derived.of_the_base == 3);

    with_64_members many;
    const std::vector<std::byte> of_many = encoded(many);
    std::map<std::string, std::uint8_t> keys;
    const auto as_a_map = cbor::structs::decode(of_many, keys);
    CHECK(as_a_map.ec == cbor::errc{});
    CHECK(keys.size() == 64);
    CHECK(keys.at("m63") == 63);
}

TEST_CASE("at_path reads into a class that lists its members and reads a member of it")
{
    const std::vector<std::byte> out = encoded(group{"team", {person{1, "a", 0}}, person{3, "c", 0}});
    person lead;
    const auto whole = cbor::at_path<"$.lead">(out, lead);
    CHECK(whole.ec == cbor::errc{});
    CHECK(lead.has_the_listed_members_of(person{3, "c", 0}));
    std::string name;
    const auto one = cbor::at_path<"$.people[0].name">(out, name);
    CHECK(one.ec == cbor::errc{});
    CHECK(name == "a");
}

// The error finder walks the listed members as it walks the members of an aggregate: the place of the error is
// the place of the item under the key "id", which here is a text.
TEST_CASE("an item of another type under a listed member gives the error and its place")
{
    struct with_a_text_as_id {
        std::string id;
        std::string name;
    };
    const std::vector<std::byte> out = encoded(with_a_text_as_id{"seven", "Ada"});
    person read;
    person_as_an_aggregate same{};
    const auto of_the_class = cbor::structs::decode(out, read);
    const auto of_the_aggregate = cbor::structs::decode(out, same);
    CHECK(of_the_class.ec == cbor::errc::incorrect_type);
    CHECK(of_the_class.offset == of_the_aggregate.offset);
}

TEST_CASE("a view in a class that lists its members points into the input")
{
    struct with_a_text {
        std::string text;
    };
    const std::vector<std::byte> out = encoded(with_a_text{"kept"});
    with_a_view read;
    const auto result = cbor::structs::decode(out, read);
    CHECK(result.ec == cbor::errc{});
    CHECK(read.shown() == "kept");
}
