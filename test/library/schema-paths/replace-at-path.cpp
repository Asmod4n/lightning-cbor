#include "lots.hpp"

namespace
{

// The member of the first of two structs gets the value. The bytes are then the message of `wanted`, and the
// second struct stays as it was. A cut is an error, and nothing was written.
template <cbor::path_expression path, class T, class V>
bool replaces(const T &from, const V &value, const T &wanted)
{
    const bytes one = encoded_by_schema(from);
    bytes two = ways::joined(one, one);
    V read{};
    const auto r = replace_at_path<path, T>(two, value);
    const auto place = at_path<path, T>(two, read).offset;
    if (!r || r.offset != place || read != value || two != ways::joined(encoded_by_schema(wanted), one))
        return false;
    for (std::size_t count = 0; count < one.size(); ++count) {
        bytes cut = the_first(count, one);
        const auto of_the_cut = replace_at_path<path, T>(cut, value);
        if (of_the_cut ? cut != the_first(count, encoded_by_schema(wanted))
                       : of_the_cut.ec != errc::unexpected_end || cut != the_first(count, one))
            return false;
    }
    return true;
}
template <cbor::path_expression path, class T, class V>
bool replaces_nothing(const bytes &message, const V &value, errc code, std::size_t place)
{
    bytes written = message;
    const auto r = replace_at_path<path, T>(written, value);
    return r.ec == code && r.offset == place && written == message;
}

} // namespace

TEST_CASE("replace_at_path writes one member and no other byte")
{
    using namespace std::chrono;
    const fixed_car value{7, -9, {1600, true}, {{{900, false}, {1100, true}}}, year{2020} / 2 / 29};
    fixed_car wanted = value;
    wanted.id = 65535;
    CHECK(replaces<"$.id">(value, std::uint16_t{65535}, wanted));
    wanted = value;
    wanted.stamp = 12;
    CHECK(replaces<"$.stamp">(value, std::int64_t{12}, wanted));
    wanted = value;
    wanted.motor = {2000, false};
    CHECK(replaces<"$.motor">(value, engine{2000, false}, wanted));
    wanted = value;
    wanted.spare[1].cc = 1;
    CHECK(replaces<"$.spare[1].cc">(value, std::uint32_t{1}, wanted));
    wanted = value;
    wanted.spare[0] = {3, true};
    CHECK(replaces<"$.spare[-2]">(value, engine{3, true}, wanted));
    lot of_dynamic_size = a_lot();
    of_dynamic_size.spare[1].turbo = true;
    CHECK(replaces<"$.spare[1].turbo">(a_lot(), true, of_dynamic_size));

    // Each head on the way is checked: the tag and the array of a struct, the array of a std::array and the
    // member itself.
    const bytes message = encoded_by_schema(value);
    const bytes of_true = ways::encoded(true);
    const std::size_t motor = place_of<"$.motor", fixed_car, engine>(message);
    const std::size_t spare = place_of<"$.spare", fixed_car, std::array<engine, 2>>(message);
    CHECK(replaces_nothing<"$.id", fixed_car>(changed(message, 0, of_true), std::uint16_t{1},
                                              errc::incorrect_type, 0));
    CHECK(replaces_nothing<"$.motor.turbo", fixed_car>(changed(message, motor, of_true), false,
                                                       errc::incorrect_type, motor));
    CHECK(replaces_nothing<"$.motor.turbo", fixed_car>(changed(message, motor + size_of_a_tag, of_true),
                                                       false, errc::incorrect_type, motor + size_of_a_tag));
    CHECK(replaces_nothing<"$.spare[1].cc", fixed_car>(changed(message, spare, of_true), std::uint32_t{1},
                                                       errc::incorrect_type, spare));
    CHECK(replaces_nothing<"$.cc", engine>(encoded_by_schema(other_engine{1.5F, true}), std::uint32_t{7},
                                           errc::incorrect_type, size_of_a_tag + 1));
    bytes other_member_is_wrong = changed(message, motor, of_true);
    CHECK(replace_at_path<"$.id", fixed_car>(other_member_is_wrong, std::uint16_t{1}));

    bytes written = message;
    CHECK_THROWS_AS((std::ignore = replace_at_path<"$.sold", fixed_car>(written, year{2021} / 2 / 30)),
                    std::invalid_argument);
    CHECK(written == message);
    std::vector<char> characters;
    cbor::schema::encode(characters, engine{1600, false});
    CHECK(replace_at_path<"$.turbo", engine>(characters, true));
    CHECK(replace_at_path<"$.cc", engine>(std::span{characters}, std::uint32_t{2000}));
    engine read{};
    CHECK(cbor::schema::decode(characters, read));
    CHECK(read == engine{2000, true});
}
