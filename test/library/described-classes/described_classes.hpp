#pragma once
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
