// The bench of cbor::schema for the dataset minecraft_savedata of the Rust serialization benchmark
// (github.com/djkoloski/rust_serialization_benchmark, commit c0c3008, MIT licence): 500 players, each with
// numbers, texts, optional members, an inventory of items, nested entities and a recipe book. The types and
// the ranges of the generator follow src/datasets/minecraft_savedata/mod.rs of that benchmark; the random
// numbers come from std::mt19937_64 and not from its generator, so the values differ from its values.
// The rows, as that benchmark names them:
//   deserialize: cbor::schema::decode of all players into native structs that keep their memory; it checks
//     each head. deserialize_unverified: unverified_decode, which checks only the bounds.
//   serialize: cbor::schema::encode into a std::vector that keeps its memory.
//   read_*: cbor::schema::at_path of one member of the players 0, 250 and 499, with no decode of the rest:
//     read_first_member reads game_type, the first member of a player; read_member_behind_the_arrays reads
//     seen_credits, which the declaration puts behind the inventory, the ender items and three optional
//     entities; read_last_member reads the last bool of the recipe book, the last member of a player.
//   read_*_by_argument: the same three reads, where the index of the player is an argument of the call (a
//     pair of braces in the path) and the compiler does not know its value.
// Each row handles as many copies of the one message as fill COLD_BYTES, each copy in a block of its own.
// Each binary reads what its own commit wrote.
#include "memory_probe.hpp"

#include <benchmark/benchmark.h>
#include <cbor/schema.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace minecraft_savedata
{

enum class GameType : std::uint8_t { Survival, Creative, Adventure, Spectator };

struct Item {
    std::int8_t count;
    std::uint8_t slot;
    std::string id;
    bool operator==(const Item &) const = default;
};
struct Abilities {
    float walk_speed;
    float fly_speed;
    bool may_fly;
    bool flying;
    bool invulnerable;
    bool may_build;
    bool instabuild;
    bool operator==(const Abilities &) const = default;
};
struct Entity {
    std::string id;
    std::tuple<double, double, double> pos;
    std::tuple<double, double, double> motion;
    std::tuple<float, float> rotation;
    float fall_distance;
    std::uint16_t fire;
    std::uint16_t air;
    bool on_ground;
    bool no_gravity;
    bool invulnerable;
    std::int32_t portal_cooldown;
    std::array<std::uint32_t, 4> uuid;
    std::optional<std::string> custom_name;
    bool custom_name_visible;
    bool silent;
    bool glowing;
    bool operator==(const Entity &) const = default;
};
struct RecipeBook {
    std::vector<std::string> recipes;
    std::vector<std::string> to_be_displayed;
    bool is_filtering_craftable;
    bool is_gui_open;
    bool is_furnace_filtering_craftable;
    bool is_furnace_gui_open;
    bool is_blasting_furnace_filtering_craftable;
    bool is_blasting_furnace_gui_open;
    bool is_smoker_filtering_craftable;
    bool is_smoker_gui_open;
    bool operator==(const RecipeBook &) const = default;
};
struct Player {
    GameType game_type;
    GameType previous_game_type;
    std::int64_t score;
    std::string dimension;
    std::uint32_t selected_item_slot;
    Item selected_item;
    std::optional<std::string> spawn_dimension;
    std::int64_t spawn_x;
    std::int64_t spawn_y;
    std::int64_t spawn_z;
    std::optional<bool> spawn_forced;
    std::uint16_t sleep_timer;
    float food_exhaustion_level;
    float food_saturation_level;
    std::uint32_t food_tick_timer;
    std::uint32_t xp_level;
    float xp_p;
    std::int32_t xp_total;
    std::int32_t xp_seed;
    std::vector<Item> inventory;
    std::vector<Item> ender_items;
    Abilities abilities;
    std::optional<std::tuple<double, double, double>> entered_nether_position;
    std::optional<std::pair<std::array<std::uint32_t, 4>, Entity>> root_vehicle;
    std::optional<Entity> shoulder_entity_left;
    std::optional<Entity> shoulder_entity_right;
    bool seen_credits;
    RecipeBook recipe_book;
    bool operator==(const Player &) const = default;
};
struct Players {
    std::vector<Player> players;
    bool operator==(const Players &) const = default;
};

}
CBOR_DEFINE_TYPE_MEMBERS(minecraft_savedata::Item, 2001);
CBOR_DEFINE_TYPE_MEMBERS(minecraft_savedata::Abilities, 2002);
CBOR_DEFINE_TYPE_MEMBERS(minecraft_savedata::Entity, 2003);
CBOR_DEFINE_TYPE_MEMBERS(minecraft_savedata::RecipeBook, 2004);
CBOR_DEFINE_TYPE_MEMBERS(minecraft_savedata::Player, 2005);
CBOR_DEFINE_TYPE_MEMBERS(minecraft_savedata::Players, 2006);

namespace
{

using namespace minecraft_savedata;

constexpr std::uint64_t seed_of_the_generator = 3141592653;
constexpr std::size_t count_of_players = 500;
constexpr std::size_t greatest_count_of_items = 40;
constexpr std::size_t greatest_count_of_ender_items = 27;
constexpr std::size_t greatest_count_of_recipes = 30;
constexpr std::size_t greatest_count_of_displayed_recipes = 10;
constexpr std::array<std::string_view, 8> ids_of_items{"dirt", "stone", "pickaxe", "sand", "gravel", "shovel", "chestplate", "steak"};
constexpr std::array<std::string_view, 8> ids_of_entities{"cow", "sheep", "zombie", "skeleton", "spider", "creeper", "parrot", "bee"};
constexpr std::array<std::string_view, 8> custom_names{"rainbow", "princess", "steve", "johnny", "missy", "coward", "fairy", "howard"};
constexpr std::array<std::string_view, 8> names_of_recipes{"pickaxe", "torch", "bow", "crafting table", "furnace", "shears", "arrow", "tnt"};
constexpr std::array<std::string_view, 3> dimensions{"overworld", "nether", "end"};

using generator = std::mt19937_64;

template <class T> T an_integer(generator &rng)
{
    return static_cast<T>(std::uniform_int_distribution<std::int64_t>{std::numeric_limits<T>::min(), std::numeric_limits<T>::max()}(rng));
}
template <class T> T a_fraction(generator &rng)
{
    return std::uniform_real_distribution<T>{0, 1}(rng);
}
bool a_bool(generator &rng)
{
    return std::uniform_int_distribution<int>{0, 1}(rng) == 1;
}
// A count below `limit`, as a range of Rust excludes its end.
std::size_t a_count_below(generator &rng, std::size_t limit)
{
    return std::uniform_int_distribution<std::size_t>{0, limit - 1}(rng);
}
template <std::size_t N> std::string one_of(generator &rng, const std::array<std::string_view, N> &texts)
{
    return std::string{texts.at(a_count_below(rng, N))};
}
template <std::size_t N> std::vector<std::string> some_of(generator &rng, const std::array<std::string_view, N> &texts, std::size_t limit)
{
    std::vector<std::string> made(a_count_below(rng, limit));
    for (std::string &text : made)
        text = one_of(rng, texts);
    return made;
}

Item an_item(generator &rng)
{
    return {an_integer<std::int8_t>(rng), an_integer<std::uint8_t>(rng), one_of(rng, ids_of_items)};
}
std::vector<Item> some_items(generator &rng, std::size_t limit)
{
    std::vector<Item> made(a_count_below(rng, limit));
    for (Item &item : made)
        item = an_item(rng);
    return made;
}
std::tuple<double, double, double> three_fractions(generator &rng)
{
    return {a_fraction<double>(rng), a_fraction<double>(rng), a_fraction<double>(rng)};
}
std::array<std::uint32_t, 4> a_uuid(generator &rng)
{
    return {an_integer<std::uint32_t>(rng), an_integer<std::uint32_t>(rng), an_integer<std::uint32_t>(rng), an_integer<std::uint32_t>(rng)};
}
Entity an_entity(generator &rng)
{
    Entity made{};
    made.id = one_of(rng, ids_of_entities);
    made.pos = three_fractions(rng);
    made.motion = three_fractions(rng);
    made.rotation = {a_fraction<float>(rng), a_fraction<float>(rng)};
    made.fall_distance = a_fraction<float>(rng);
    made.fire = an_integer<std::uint16_t>(rng);
    made.air = an_integer<std::uint16_t>(rng);
    made.on_ground = a_bool(rng);
    made.no_gravity = a_bool(rng);
    made.invulnerable = a_bool(rng);
    made.portal_cooldown = an_integer<std::int32_t>(rng);
    made.uuid = a_uuid(rng);
    if (a_bool(rng))
        made.custom_name = one_of(rng, custom_names);
    made.custom_name_visible = a_bool(rng);
    made.silent = a_bool(rng);
    made.glowing = a_bool(rng);
    return made;
}
RecipeBook a_recipe_book(generator &rng)
{
    RecipeBook made{};
    made.recipes = some_of(rng, names_of_recipes, greatest_count_of_recipes);
    made.to_be_displayed = some_of(rng, names_of_recipes, greatest_count_of_displayed_recipes);
    made.is_filtering_craftable = a_bool(rng);
    made.is_gui_open = a_bool(rng);
    made.is_furnace_filtering_craftable = a_bool(rng);
    made.is_furnace_gui_open = a_bool(rng);
    made.is_blasting_furnace_filtering_craftable = a_bool(rng);
    made.is_blasting_furnace_gui_open = a_bool(rng);
    made.is_smoker_filtering_craftable = a_bool(rng);
    made.is_smoker_gui_open = a_bool(rng);
    return made;
}
Player a_player(generator &rng)
{
    Player made{};
    made.game_type = static_cast<GameType>(a_count_below(rng, 4));
    made.previous_game_type = static_cast<GameType>(a_count_below(rng, 4));
    made.score = an_integer<std::int64_t>(rng);
    made.dimension = one_of(rng, dimensions);
    made.selected_item_slot = an_integer<std::uint32_t>(rng);
    made.selected_item = an_item(rng);
    if (a_bool(rng))
        made.spawn_dimension = one_of(rng, dimensions);
    made.spawn_x = an_integer<std::int64_t>(rng);
    made.spawn_y = an_integer<std::int64_t>(rng);
    made.spawn_z = an_integer<std::int64_t>(rng);
    if (a_bool(rng))
        made.spawn_forced = a_bool(rng);
    made.sleep_timer = an_integer<std::uint16_t>(rng);
    made.food_exhaustion_level = a_fraction<float>(rng);
    made.food_saturation_level = a_fraction<float>(rng);
    made.food_tick_timer = an_integer<std::uint32_t>(rng);
    made.xp_level = an_integer<std::uint32_t>(rng);
    made.xp_p = a_fraction<float>(rng);
    made.xp_total = an_integer<std::int32_t>(rng);
    made.xp_seed = an_integer<std::int32_t>(rng);
    made.inventory = some_items(rng, greatest_count_of_items);
    made.ender_items = some_items(rng, greatest_count_of_ender_items);
    made.abilities = {a_fraction<float>(rng), a_fraction<float>(rng), a_bool(rng), a_bool(rng), a_bool(rng), a_bool(rng), a_bool(rng)};
    if (a_bool(rng))
        made.entered_nether_position = three_fractions(rng);
    if (a_bool(rng))
        made.root_vehicle.emplace(a_uuid(rng), an_entity(rng));
    if (a_bool(rng))
        made.shoulder_entity_left = an_entity(rng);
    if (a_bool(rng))
        made.shoulder_entity_right = an_entity(rng);
    made.seen_credits = a_bool(rng);
    made.recipe_book = a_recipe_book(rng);
    return made;
}

const Players &the_players()
{
    static const Players made = [] {
        generator rng{seed_of_the_generator};
        Players all;
        for (std::size_t i = 0; i < count_of_players; ++i)
            all.players.push_back(a_player(rng));
        return all;
    }();
    return made;
}

const std::vector<std::byte> &the_message()
{
    static const std::vector<std::byte> made = [] {
        std::vector<std::byte> message;
        cbor::schema::encode(message, the_players());
        return message;
    }();
    return made;
}

std::size_t copies()
{
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    return std::max<std::size_t>(1, static_cast<std::size_t>(std::stoull(std::string{given})) / the_message().size());
}

template <class Read> void read_every_player(benchmark::State &state, Read read)
{
    const std::vector<std::vector<std::byte>> all(copies(), the_message());
    Players value{};
    for (auto _ : state) {
        for (const std::vector<std::byte> &copy : all) {
            if (!read(std::span<const std::byte>{copy}, value)) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            benchmark::DoNotOptimize(value);
        }
    }
    if (value != the_players())
        throw std::logic_error("bench: the players are not the ones that were written");
    state.counters["bytes_of_the_message"] = static_cast<double>(the_message().size());
    state.counters["copies"] = static_cast<double>(all.size());
}

void deserialize(benchmark::State &state)
{
    read_every_player(state, [](std::span<const std::byte> from, Players &to) {
        auto r = cbor::schema::decode(from, to);
        return static_cast<bool>(r);
    });
}
void deserialize_unverified(benchmark::State &state)
{
    read_every_player(state, [](std::span<const std::byte> from, Players &to) {
        auto r = cbor::schema::unverified_decode(from, to);
        return static_cast<bool>(r);
    });
}
void serialize(benchmark::State &state)
{
    const Players &value = the_players();
    const std::size_t count = copies();
    std::vector<std::byte> message;
    for (auto _ : state) {
        for (std::size_t i = 0; i < count; ++i) {
            message.clear();
            cbor::schema::encode(message, value);
            benchmark::DoNotOptimize(message);
        }
    }
    if (message != the_message())
        throw std::logic_error("bench: the message is not the one that was written before");
}

template <class First, class Middle, class Last, class Expected>
void read_one_member_of_three_players(benchmark::State &state, First first, Middle middle, Last last, Expected expected)
{
    const std::vector<std::vector<std::byte>> all(copies(), the_message());
    const Players &players = the_players();
    for (auto _ : state) {
        std::uint64_t sum = 0;
        for (const std::vector<std::byte> &copy : all)
            sum += first(copy) + middle(copy) + last(copy);
        benchmark::DoNotOptimize(sum);
        if (sum != all.size() * (expected(players.players.at(0)) + expected(players.players.at(250)) + expected(players.players.at(499)))) [[unlikely]]
            throw std::logic_error("bench: a member is not the one that was written");
    }
}

template <cbor::path_expression path, class V> std::uint64_t the_member_at(const std::vector<std::byte> &copy)
{
    V value{};
    auto r = cbor::schema::at_path<Players, path>(copy, value);
    if (!r) [[unlikely]]
        throw std::logic_error("bench: a message was refused");
    return static_cast<std::uint64_t>(value);
}

// Reads one member of the players 0, 250 and 499 of each copy, where the index is an argument of the call.
// The indices lie in a local array that the compiler must treat as unknown.
template <cbor::path_expression path, class V, class Expected>
void read_one_member_of_three_players_by_argument(benchmark::State &state, Expected expected)
{
    const std::vector<std::vector<std::byte>> all(copies(), the_message());
    const Players &players = the_players();
    std::array<std::size_t, 3> indices{0, 250, 499};
    benchmark::DoNotOptimize(indices);
    for (auto _ : state) {
        std::uint64_t sum = 0;
        for (const std::vector<std::byte> &copy : all) {
            for (const std::size_t index : indices) {
                V value{};
                auto r = cbor::schema::at_path<Players, path>(copy, value, index);
                if (!r) [[unlikely]]
                    throw std::logic_error("bench: a message was refused");
                sum += static_cast<std::uint64_t>(value);
            }
        }
        benchmark::DoNotOptimize(sum);
        if (sum != all.size() * (expected(players.players.at(0)) + expected(players.players.at(250)) +
                                 expected(players.players.at(499)))) [[unlikely]]
            throw std::logic_error("bench: a member is not the one that was written");
    }
}

void read_first_member_by_argument(benchmark::State &state)
{
    read_one_member_of_three_players_by_argument<"$.players[{}].game_type", GameType>(
        state, [](const Player &player) { return static_cast<std::uint64_t>(player.game_type); });
}
void read_member_behind_the_arrays_by_argument(benchmark::State &state)
{
    read_one_member_of_three_players_by_argument<"$.players[{}].seen_credits", bool>(
        state, [](const Player &player) { return static_cast<std::uint64_t>(player.seen_credits); });
}
void read_last_member_by_argument(benchmark::State &state)
{
    read_one_member_of_three_players_by_argument<"$.players[{}].recipe_book.is_smoker_gui_open", bool>(
        state, [](const Player &player) { return static_cast<std::uint64_t>(player.recipe_book.is_smoker_gui_open); });
}

// The same three reads as read_first_member, given as three closures. A closure has a type of its own, so
// the compiler can put each read into the loop; a pointer to a function, as the rows above give it, is one
// type for all three.
void read_first_member_as_closures(benchmark::State &state)
{
    read_one_member_of_three_players(
        state, [](const std::vector<std::byte> &copy) { return the_member_at<"$.players[0].game_type", GameType>(copy); },
        [](const std::vector<std::byte> &copy) { return the_member_at<"$.players[250].game_type", GameType>(copy); },
        [](const std::vector<std::byte> &copy) { return the_member_at<"$.players[499].game_type", GameType>(copy); },
        [](const Player &player) { return static_cast<std::uint64_t>(player.game_type); });
}

// One read of each copy, of player 250 only, so that no read can share work with another read of the same
// message.
void read_first_member_of_one_player(benchmark::State &state)
{
    const std::vector<std::vector<std::byte>> all(copies(), the_message());
    const std::uint64_t expected = static_cast<std::uint64_t>(the_players().players.at(250).game_type);
    for (auto _ : state) {
        std::uint64_t sum = 0;
        for (const std::vector<std::byte> &copy : all)
            sum += the_member_at<"$.players[250].game_type", GameType>(copy);
        benchmark::DoNotOptimize(sum);
        if (sum != all.size() * expected) [[unlikely]]
            throw std::logic_error("bench: a member is not the one that was written");
    }
}

void read_first_member(benchmark::State &state)
{
    read_one_member_of_three_players(
        state, the_member_at<"$.players[0].game_type", GameType>, the_member_at<"$.players[250].game_type", GameType>,
        the_member_at<"$.players[499].game_type", GameType>,
        [](const Player &player) { return static_cast<std::uint64_t>(player.game_type); });
}
void read_member_behind_the_arrays(benchmark::State &state)
{
    read_one_member_of_three_players(
        state, the_member_at<"$.players[0].seen_credits", bool>, the_member_at<"$.players[250].seen_credits", bool>,
        the_member_at<"$.players[499].seen_credits", bool>,
        [](const Player &player) { return static_cast<std::uint64_t>(player.seen_credits); });
}
void read_last_member(benchmark::State &state)
{
    read_one_member_of_three_players(
        state, the_member_at<"$.players[0].recipe_book.is_smoker_gui_open", bool>,
        the_member_at<"$.players[250].recipe_book.is_smoker_gui_open", bool>,
        the_member_at<"$.players[499].recipe_book.is_smoker_gui_open", bool>,
        [](const Player &player) { return static_cast<std::uint64_t>(player.recipe_book.is_smoker_gui_open); });
}

BENCHMARK(deserialize);
BENCHMARK(deserialize_unverified);
BENCHMARK(serialize);
BENCHMARK(read_first_member);
BENCHMARK(read_member_behind_the_arrays);
BENCHMARK(read_last_member);
BENCHMARK(read_first_member_as_closures);
BENCHMARK(read_first_member_of_one_player);
BENCHMARK(read_first_member_by_argument);
BENCHMARK(read_member_behind_the_arrays_by_argument);
BENCHMARK(read_last_member_by_argument);

}

namespace
{
BENCHMARK(memory_probe)->Name("memory_probe_after");
}

BENCHMARK_MAIN();
