#include "structs.hpp"

namespace described
{

// A class that is no aggregate. The description does not name `cache`, so a read leaves it as it was.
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
    bool operator==(const person &other) const
    {
        return id == other.id && name == other.name && town == other.town;
    }
};
struct person_as_an_aggregate {
    std::uint32_t id;
    std::string name;
    std::optional<std::string> town;
};
class reading
{
  public:
    std::uint64_t first = 0;
    std::uint64_t kept_by_the_class = 77;
    std::uint64_t second = 0;
    reading() = default;
    reading(std::uint64_t one, std::uint64_t two) : first{one}, second{two} {}
    bool operator==(const reading &) const = default;
};
struct reading_as_an_aggregate {
    std::uint64_t second;
    std::uint64_t first;
};
struct base {
    int of_the_base = 3;
};
struct with_a_base : base {
    std::uint8_t own = 0;
    bool operator==(const with_a_base &other) const { return own == other.own; }
};
// An aggregate with a list writes the members of the list only.
struct partly_hidden {
    std::uint8_t own;
    std::uint8_t hidden;
};
template <class T> struct crate {
    T inside{};
    crate() = default;
    explicit crate(T value) : inside{std::move(value)} {}
    bool operator==(const crate &) const = default;
};

} // namespace described
CBOR_DEFINE_TYPE_MEMBERS(described::person, 2001, town, name, id);
CBOR_DEFINE_TYPE(described::person_as_an_aggregate, 2001);
CBOR_DEFINE_TYPE_MEMBERS(described::reading, 2001, second, first);
CBOR_DEFINE_TYPE(described::reading_as_an_aggregate, 2001);
CBOR_DEFINE_TYPE_MEMBERS(described::with_a_base, 2001, own);
CBOR_DEFINE_TYPE_MEMBERS(described::partly_hidden, 2001, own);
CBOR_DEFINE_TYPE_MEMBERS(described::crate<std::uint8_t>, 2001, inside);
// A description by hand can hold for every instance of a template and can give a member another name.
template <class T> struct cbor::describe_members<described::crate<T>> {
    static constexpr std::uint64_t tag{2001};
    static constexpr std::tuple pointers{&described::crate<T>::inside};
    static constexpr std::array<std::string_view, 1> names{"another name"};
};

TEST_CASE("a described class is written and read as the aggregate with the members of its list")
{
    using namespace described;
    using map_of_one = std::map<std::string, std::uint8_t>;
    CHECK(every_way_but_replace(person{7, "Ada", 1}) ==
          encoded(person_as_an_aggregate{7, "Ada", std::nullopt}));
    CHECK(every_way(with_a_base{{}, 4}) == encoded(tagged_item<map_of_one, 2001>{{{"own", 4}}}));
    CHECK(encoded(partly_hidden{4, 9}) == encoded(with_a_base{{}, 4}));
    CHECK(every_way(crate<std::uint8_t>{3}) == encoded(tagged_item<map_of_one, 2001>{{{"inside", 3}}}));
    CHECK(every_way_but_replace(crate<std::string>{"s"}) ==
          encoded(tagged_item<map_of_texts, 2001>{{{"another name", "s"}}}));
    CHECK(every_way(reading{1, 2}) == encoded(reading_as_an_aggregate{2, 1}));
    CHECK(ways::encoded_by_schema(reading{1, 2}) == ways::encoded_by_schema(reading_as_an_aggregate{2, 1}));
    every_way_but_replace(std::vector<person>{{1, "a", 0}, {2, "b", 0}});
    every_way_but_replace(std::optional<person>{{3, "c", 0}});
    // Longer than the loop that handles many elements at once.
    every_way_but_replace(std::vector<reading>(100, {1, 1000}));

    person a_person{1, "before", 42};
    CHECK(cbor::structs::decode(encoded(person{7, "Ada", 1}), a_person));
    CHECK(a_person.cached() == 42);
    CHECK(cbor::schema::decode(ways::encoded_by_schema(person{8, "Ada", 1}), a_person));
    CHECK(a_person.id == 8);
    CHECK(a_person.cached() == 42);
    partly_hidden read{0, 8};
    CHECK(cbor::structs::decode(encoded(partly_hidden{4, 9}), read));
    CHECK(read.own == 4);
    CHECK(read.hidden == 8);
}
