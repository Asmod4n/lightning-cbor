#include <cbor/path.hpp>
#include <cbor/structs.hpp>
#include <doctest/doctest.h>

#include <array>
#include <cstdint>
#include <deque>
#include <limits>
#include <map>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <variant>
#include <vector>

namespace
{

struct dog {
    std::string name;
    std::int64_t legs = 0;
    bool operator==(const dog &) const = default;
};
struct cat {
    std::string name;
    bool sleeps = false;
    bool operator==(const cat &) const = default;
};
// A struct whose tag has a head of nine bytes, and one of five bytes.
struct fish {
    std::int64_t fins = 0;
    bool operator==(const fish &) const = default;
};
struct bird {
    std::string song;
    bool operator==(const bird &) const = default;
};
// A struct that names its tag from outside, with a head of one byte.
struct snail {
    std::int64_t speed = 0;
    bool operator==(const snail &) const = default;
};

}
CBOR_DEFINE_TYPE(dog, 3101);
CBOR_DEFINE_TYPE(cat, 3102);
CBOR_DEFINE_TYPE(fish, std::numeric_limits<std::uint64_t>::max() - 1);
CBOR_DEFINE_TYPE(bird, 70000);

CBOR_DEFINE_TYPE(snail, 31);

namespace
{

using code = cbor::tagged_item<std::string, 3103>;
using pet = std::variant<dog, cat, fish, bird, snail, code>;

struct owner {
    std::string name;
    pet first;
    std::vector<pet> others;
    std::map<std::string, pet> by_name;
    std::optional<pet> guest;
    bool operator==(const owner &) const = default;
};

template <class T> std::vector<std::byte> encoded(const T &value)
{
    std::vector<std::byte> bytes;
    cbor::structs::encode(bytes, value);
    return bytes;
}

// The compiler writes and reads each alternative. No cut of the bytes reads outside of them: each cut is an
// error, and the value then holds the first alternative with its default.
constexpr bool a_variant_comes_back_and_every_cut_is_an_error()
{
    for (const pet &written : {pet{dog{"rex", 4}}, pet{cat{"tom", true}}, pet{fish{7}}, pet{snail{1}}, pet{code{"abc"}}}) {
        std::vector<std::byte> bytes;
        cbor::structs::encode(bytes, written);
        pet read{cat{"set before the call", true}};
        auto r = cbor::structs::decode(bytes, read);
        if (!r || r.offset != bytes.size() || !(read == written))
            return false;
        for (std::size_t kept = 0; kept < bytes.size(); ++kept) {
            pet cut{cat{"set before the call", true}};
            auto of_the_cut = cbor::structs::decode(std::span{bytes}.first(kept), cut);
            if (of_the_cut || of_the_cut.ec != cbor::errc::unexpected_end || !(cut == pet{}))
                return false;
        }
    }
    return true;
}
static_assert(a_variant_comes_back_and_every_cut_is_an_error());

}

// The declaration of a std::variant in cbor::structs says: the item of the alternative that the variant holds
// is written, which starts with its tag, and nothing is added; the read selects the alternative by the tag.
// The tags here have heads of one, three, five and nine bytes.
TEST_CASE("a variant writes the item of its alternative and reads it back by the tag")
{
    for (const pet &written : {pet{dog{"rex", 4}}, pet{cat{"tom", true}}, pet{fish{7}}, pet{bird{"tweet"}}, pet{snail{1}},
                               pet{code{"abc"}}}) {
        const std::vector<std::byte> bytes = encoded(written);
        pet read;
        auto r = cbor::structs::decode(bytes, read);
        REQUIRE(r);
        CHECK(r.offset == bytes.size());
        CHECK(read == written);
        CHECK(read.index() == written.index());
    }
    // The bytes of the variant are the bytes of its alternative alone.
    CHECK(encoded(pet{dog{"rex", 4}}) == encoded(dog{"rex", 4}));
    CHECK(encoded(pet{code{"abc"}}) == encoded(code{"abc"}));
    // So a struct reads what a variant wrote, and a variant reads what a struct wrote.
    cat alone;
    auto of_the_struct = cbor::structs::decode(encoded(pet{cat{"tom", true}}), alone);
    REQUIRE(of_the_struct);
    CHECK(alone == cat{"tom", true});
}

// A variant is a data item as every other: a member, an element, a value of a map, the value of an optional.
TEST_CASE("a variant nests in a struct, a vector, a map and an optional")
{
    const owner written{"ann", dog{"rex", 4}, {cat{"tom", false}, snail{2}, dog{"b", 3}}, {{"x", fish{2}}, {"y", code{"q"}}},
                        bird{"la"}};
    const std::vector<std::byte> bytes = encoded(written);
    owner read;
    auto r = cbor::structs::decode(bytes, read);
    REQUIRE(r);
    CHECK(read == written);
    owner with_no_guest = written;
    with_no_guest.guest.reset();
    owner again;
    auto of_the_second = cbor::structs::decode(encoded(with_no_guest), again);
    REQUIRE(of_the_second);
    CHECK(again == with_no_guest);
    // A path reads a variant as its value: the walk to the member does not pass the tag that selects.
    pet first;
    auto by_path = cbor::structs::at_path<"$.first">(bytes, first);
    REQUIRE(by_path);
    CHECK(first == pet{dog{"rex", 4}});
    pet second_of_the_others;
    auto by_index = cbor::structs::at_path<"$.others[1]">(bytes, second_of_the_others);
    REQUIRE(by_index);
    CHECK(second_of_the_others == pet{snail{2}});
    // A path goes through the tag into a member of the alternative, as it goes through the tag of a struct.
    std::string_view name;
    auto into_the_alternative = cbor::structs::at_path<"$.first.name">(bytes, name);
    REQUIRE(into_the_alternative);
    CHECK(name == "rex");
}

// The declaration says: an item that is no tag, and a tag number that no alternative has, are an incorrect
// type at the place of the tag, and the value then holds the first alternative with its default.
TEST_CASE("a variant refuses an item with no tag and a tag that no alternative has")
{
    using two = std::variant<dog, cat>;
    two read{cat{"set before the call", true}};
    auto of_another_tag = cbor::structs::decode(encoded(fish{3}), read);
    CHECK(of_another_tag.ec == cbor::errc::incorrect_type);
    CHECK(of_another_tag.offset == 0);
    CHECK(read == two{});
    read = cat{"set before the call", true};
    auto of_no_tag = cbor::structs::decode(encoded(std::map<std::string, std::string>{{"name", "x"}}), read);
    CHECK(of_no_tag.ec == cbor::errc::incorrect_type);
    CHECK(of_no_tag.offset == 0);
    CHECK(read == two{});
    // The tag of one alternative before the content of another: the error is inside the content, and the
    // value is the first alternative, not a part of the selected one.
    const std::vector<std::byte> a_cat = encoded(cat{"tom", true});
    const std::vector<std::byte> a_code = encoded(code{"abc"});
    const std::size_t size_of_a_tag_head_of_three_bytes = 3;
    std::vector<std::byte> tag_of_the_cat_on_a_text(a_cat.begin(), a_cat.begin() + size_of_a_tag_head_of_three_bytes);
    tag_of_the_cat_on_a_text.append_range(std::span{a_code}.subspan(size_of_a_tag_head_of_three_bytes));
    std::variant<dog, cat, code> mixed{code{"set before the call"}};
    auto of_the_mix = cbor::structs::decode(tag_of_the_cat_on_a_text, mixed);
    CHECK(of_the_mix.ec == cbor::errc::incorrect_type);
    CHECK(of_the_mix.offset == size_of_a_tag_head_of_three_bytes);
    CHECK(mixed == std::variant<dog, cat, code>{});
    // In a member, the place of the error is the place of the tag in the message.
    struct holder {
        std::string before;
        two animal;
    };
    const std::vector<std::byte> with_a_fish = encoded(std::map<std::string, fish>{{"animal", fish{1}}});
    holder into{};
    auto in_a_member = cbor::structs::decode(with_a_fish, into);
    CHECK(in_a_member.ec == cbor::errc::incorrect_type);
    const std::vector<std::byte> a_fish = encoded(fish{1});
    CHECK(in_a_member.offset == with_a_fish.size() - a_fish.size());
}

// The declaration of encode says that it throws std::invalid_argument for a std::variant that holds no value, and
// that a std::vector keeps what it held before. A variant holds no value after an exception in emplace: here a
// std::deque longer than its max_size throws std::length_error. libstdc++ keeps the old value where the new
// alternative is a std::string or a std::vector, so the alternative is a std::deque.
TEST_CASE("encode throws for a variant that holds no value and leaves the destination as it was")
{
    using texts = std::deque<std::string>;
    std::variant<std::uint8_t, texts> empty{std::uint8_t{1}};
    CHECK_THROWS_AS(empty.emplace<1>(texts{}.max_size() + 1), std::length_error);
    REQUIRE(empty.valueless_by_exception());

    const std::vector<std::byte> before = encoded(std::string{"before"});
    std::vector<std::byte> grown = before;
    CHECK_THROWS_AS(std::ignore = cbor::structs::encode(grown, empty), std::invalid_argument);
    CHECK(grown == before);
    std::array<std::byte, 16> fixed{};
    CHECK_THROWS_AS(std::ignore = cbor::structs::encode(fixed, empty), std::invalid_argument);

    // In a struct, the variant is a member, and the vector keeps what it held before too.
    struct holder {
        std::string name;
        std::variant<std::uint8_t, texts> value;
    };
    holder with_an_empty_member{"name", std::uint8_t{2}};
    CHECK_THROWS_AS(with_an_empty_member.value.emplace<1>(texts{}.max_size() + 1), std::length_error);
    REQUIRE(with_an_empty_member.value.valueless_by_exception());
    CHECK_THROWS_AS(std::ignore = cbor::structs::encode(grown, with_an_empty_member), std::invalid_argument);
    CHECK(grown == before);
}
