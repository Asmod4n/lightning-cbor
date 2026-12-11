// The bench of cbor::schema against FlatBuffers 23.5.26 and against cbor::structs for the carsales data: a
// parking lot of 1000 cars, each with two texts, four wheels, an engine and 14 numbers and bools. The data is
// bench/cars.json of mbedded-cbor, which the run finds at /others/carsales/cars.json; nlohmann/json reads it
// once, before the measurement. The schema of FlatBuffers is bench/function/carsales.fbs, and flatc makes its
// header into bench/generated/. Each row reads as many copies of the one message as fill COLD_BYTES in
// cbor::schema, each copy in a block of its own.
// Rows that read the one member $.cars[500].engine.cc:
//   schema_one_member: cbor::schema::at_path, which checks the type of each item on the way.
//   schema_one_member_unverified: cbor::schema::unverified_at_path, which checks only the bounds.
//   flatbuffers_one_member_verified: the accessors of FlatBuffers after its Verifier accepted the message.
//   flatbuffers_one_member: the accessors with no Verifier, which make no bounds check.
//   structs_one_member: cbor::structs::at_path over the message of cbor::structs, a map with a name for each member.
// Rows that read every member of every car into the same native struct, whose texts and arrays keep their
// memory from one read to the next:
//   schema_every_member and schema_every_member_unverified: cbor::schema::decode and unverified_decode.
//   flatbuffers_every_member_verified and flatbuffers_every_member: each accessor, with and with no Verifier.
//   structs_every_member: cbor::structs::decode.
// Rows that read the one member engine.cc of cars and sum it; a macro of the build chooses the arm of each row.
//   schema_one_member_of_every_car, every car of the message of cbor::schema. No macro: cbor::schema::decode of
//     the whole lot and a loop. ARM_INDEX: cbor::schema::at_path with an index argument, once for each car.
//     ARM_SELECTOR: one call of cbor::schema::at_path with the wildcard selector and a function.
//   structs_one_member_of_every_car, every car of the message of cbor::structs. No macro: cbor::structs::decode
//     and a loop. ARM_SELECTOR: one call of cbor::structs::at_path with the wildcard selector and a function.
//   structs_one_member_of_ten_cars, the cars 0, 100, ... 900 of the message of cbor::structs. No macro:
//     cbor::structs::at_path with an index argument, once for each of the ten cars, each from the first byte.
//     ARM_SELECTOR: one call of cbor::structs::at_path with the array slice selector 0:1000:100 and a function.
// Before the measurement, each arm must give back the lot that the JSON holds, or the bench ends.
// g++ reports a possible null pointer in a function of the FlatBuffers header where that function is inlined
// into this file, and the bench builds with that warning as an error.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic ignored "-Wnull-dereference"
#endif
#include "memory_probe.hpp"

#include <benchmark/benchmark.h>
#include <carsales_generated.h>
#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace carsales
{

struct Wheel {
    std::uint16_t diameter;
    float air_pressure;
    bool snow_tires;
    bool operator==(const Wheel &) const = default;
};
struct Engine {
    std::uint16_t horsepower;
    std::uint8_t cylinders;
    std::uint32_t cc;
    bool uses_gas;
    bool uses_electric;
    bool operator==(const Engine &) const = default;
};
struct Car {
    std::string make;
    std::string model;
    std::uint8_t color;
    std::uint8_t seats;
    std::uint8_t doors;
    std::vector<Wheel> wheels;
    std::uint16_t length;
    std::uint16_t width;
    std::uint16_t height;
    std::uint32_t weight;
    Engine engine;
    float fuel_capacity;
    float fuel_level;
    bool has_power_windows;
    bool has_power_steering;
    bool has_cruise_control;
    std::uint8_t cup_holders;
    bool has_nav_system;
    bool operator==(const Car &) const = default;
};
struct ParkingLot {
    std::vector<Car> cars;
    bool operator==(const ParkingLot &) const = default;
};

}
CBOR_DEFINE_TYPE(carsales::Wheel, 2001);
CBOR_DEFINE_TYPE(carsales::Engine, 2002);
CBOR_DEFINE_TYPE(carsales::Car, 2003);
CBOR_DEFINE_TYPE(carsales::ParkingLot, 2004);

namespace
{

using carsales::Car;
using carsales::Engine;
using carsales::ParkingLot;
using carsales::Wheel;

const ParkingLot &the_lot()
{
    static const ParkingLot made = [] {
        std::ifstream file{"/others/carsales/cars.json"};
        if (!file)
            throw std::logic_error("bench: /others/carsales/cars.json is not there");
        const nlohmann::json all = nlohmann::json::parse(file);
        ParkingLot lot;
        for (const nlohmann::json &c : all) {
            Car car{};
            car.make = c.at("make").get<std::string>();
            car.model = c.at("model").get<std::string>();
            car.color = c.at("color").get<std::uint8_t>();
            car.seats = c.at("seats").get<std::uint8_t>();
            car.doors = c.at("doors").get<std::uint8_t>();
            for (const nlohmann::json &w : c.at("wheels"))
                car.wheels.push_back({w.at("diameter").get<std::uint16_t>(), w.at("airPressure").get<float>(),
                                      w.at("snowTires").get<bool>()});
            car.length = c.at("length").get<std::uint16_t>();
            car.width = c.at("width").get<std::uint16_t>();
            car.height = c.at("height").get<std::uint16_t>();
            car.weight = c.at("weight").get<std::uint32_t>();
            const nlohmann::json &e = c.at("engine");
            car.engine = {e.at("horsepower").get<std::uint16_t>(), e.at("cylinders").get<std::uint8_t>(),
                          e.at("cc").get<std::uint32_t>(), e.at("usesGas").get<bool>(), e.at("usesElectric").get<bool>()};
            car.fuel_capacity = c.at("fuelCapacity").get<float>();
            car.fuel_level = c.at("fuelLevel").get<float>();
            car.has_power_windows = c.at("hasPowerWindows").get<bool>();
            car.has_power_steering = c.at("hasPowerSteering").get<bool>();
            car.has_cruise_control = c.at("hasCruiseControl").get<bool>();
            car.cup_holders = c.at("cupHolders").get<std::uint8_t>();
            car.has_nav_system = c.at("hasNavSystem").get<bool>();
            lot.cars.push_back(std::move(car));
        }
        return lot;
    }();
    return made;
}

std::vector<std::byte> schema_message()
{
    std::vector<std::byte> message;
    cbor::schema::encode(message, the_lot());
    return message;
}

std::vector<std::byte> structs_message()
{
    std::vector<std::byte> message;
    cbor::structs::encode(message, the_lot());
    return message;
}

// Writes the lot into the builder, which the caller has cleared. FlatBuffers has no write from a struct of
// the user, so the caller of the library writes this code for each type.
void write_the_lot_with_flatbuffers(flatbuffers::FlatBufferBuilder &builder)
{
    std::vector<flatbuffers::Offset<fbcar::Car>> cars;
    for (const Car &c : the_lot().cars) {
        const auto make = builder.CreateString(c.make);
        const auto model = builder.CreateString(c.model);
        std::vector<fbcar::Wheel> wheels;
        for (const Wheel &w : c.wheels)
            wheels.emplace_back(w.diameter, w.air_pressure, w.snow_tires);
        const auto wheels_written = builder.CreateVectorOfStructs(wheels);
        const fbcar::Engine engine{c.engine.horsepower, c.engine.cylinders, c.engine.cc, c.engine.uses_gas,
                                   c.engine.uses_electric};
        cars.push_back(fbcar::CreateCar(builder, make, model, c.color, c.seats, c.doors, wheels_written, c.length,
                                        c.width, c.height, c.weight, &engine, c.fuel_capacity, c.fuel_level,
                                        c.has_power_windows, c.has_power_steering, c.has_cruise_control,
                                        c.cup_holders, c.has_nav_system));
    }
    builder.Finish(fbcar::CreateParkingLot(builder, builder.CreateVector(cars)));
}

std::vector<std::uint8_t> flatbuffers_message()
{
    flatbuffers::FlatBufferBuilder builder;
    builder.ForceDefaults(true);
    write_the_lot_with_flatbuffers(builder);
    const auto message = builder.GetBufferSpan();
    return {message.begin(), message.end()};
}

// The count of copies of the message of cbor::schema that fills COLD_BYTES; every row reads this count.
std::size_t copies()
{
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    static const std::size_t size_of_the_schema_message = schema_message().size();
    return std::max<std::size_t>(1, static_cast<std::size_t>(std::stoull(std::string{given})) / size_of_the_schema_message);
}

template <class Byte> std::vector<std::vector<Byte>> copies_of(const std::vector<Byte> &message)
{
    return std::vector<std::vector<Byte>>(copies(), message);
}

void take_every_member(const fbcar::ParkingLot &from, ParkingLot &to)
{
    const auto &cars = *from.cars();
    to.cars.resize(cars.size());
    for (auto [car, c] : std::views::zip(to.cars, cars)) {
        car.make.assign(c->make()->string_view());
        car.model.assign(c->model()->string_view());
        car.color = c->color();
        car.seats = c->seats();
        car.doors = c->doors();
        const auto &wheels = *c->wheels();
        car.wheels.resize(wheels.size());
        for (auto [wheel, w] : std::views::zip(car.wheels, wheels))
            wheel = {w->diameter(), w->air_pressure(), w->snow_tires()};
        car.length = c->length();
        car.width = c->width();
        car.height = c->height();
        car.weight = c->weight();
        const fbcar::Engine &e = *c->engine();
        car.engine = {e.horsepower(), e.cylinders(), e.cc(), e.uses_gas(), e.uses_electric()};
        car.fuel_capacity = c->fuel_capacity();
        car.fuel_level = c->fuel_level();
        car.has_power_windows = c->has_power_windows();
        car.has_power_steering = c->has_power_steering();
        car.has_cruise_control = c->has_cruise_control();
        car.cup_holders = c->cup_holders();
        car.has_nav_system = c->has_nav_system();
    }
}

bool flatbuffers_accepts(std::span<const std::uint8_t> message)
{
    flatbuffers::Verifier verifier{message.data(), message.size()};
    return verifier.VerifyBuffer<fbcar::ParkingLot>(nullptr);
}

constexpr unsigned index_of_the_car = 500;

template <class Byte, class Read>
void read_one_member_of_each_copy(benchmark::State &state, const std::vector<Byte> &message, Read read)
{
    const std::vector<std::vector<Byte>> all = copies_of(message);
    std::uint32_t cc = 0;
    if (!read(std::span<const Byte>{all.front()}, cc) || cc != the_lot().cars.at(index_of_the_car).engine.cc)
        throw std::logic_error("bench: the member is not the one of the lot");
    for (auto _ : state) {
        std::uint64_t sum = 0;
        for (const std::vector<Byte> &copy : all) {
            if (!read(std::span<const Byte>{copy}, cc)) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            sum += cc;
        }
        benchmark::DoNotOptimize(sum);
    }
    state.SetItemsProcessed(state.iterations() * static_cast<benchmark::IterationCount>(all.size()));
    state.counters["bytes_of_the_message"] = static_cast<double>(message.size());
}

template <class Byte, class Read>
void read_every_member_of_each_copy(benchmark::State &state, const std::vector<Byte> &message, Read read)
{
    const std::vector<std::vector<Byte>> all = copies_of(message);
    ParkingLot lot{};
    if (!read(std::span<const Byte>{all.front()}, lot) || lot != the_lot())
        throw std::logic_error("bench: the lot is not the one of the JSON");
    for (auto _ : state) {
        for (const std::vector<Byte> &copy : all) {
            if (!read(std::span<const Byte>{copy}, lot)) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            benchmark::DoNotOptimize(lot);
        }
    }
    state.SetItemsProcessed(state.iterations() * static_cast<benchmark::IterationCount>(all.size()));
    state.counters["bytes_of_the_message"] = static_cast<double>(message.size());
}

void schema_one_member(benchmark::State &state)
{
    read_one_member_of_each_copy(state, schema_message(), [](std::span<const std::byte> from, std::uint32_t &cc) {
        auto r = cbor::schema::at_path<ParkingLot, "$.cars[500].engine.cc">(from, cc);
        return static_cast<bool>(r);
    });
}
void schema_one_member_unverified(benchmark::State &state)
{
    read_one_member_of_each_copy(state, schema_message(), [](std::span<const std::byte> from, std::uint32_t &cc) {
        auto r = cbor::schema::unverified_at_path<ParkingLot, "$.cars[500].engine.cc">(from, cc);
        return static_cast<bool>(r);
    });
}
void flatbuffers_one_member_verified(benchmark::State &state)
{
    read_one_member_of_each_copy(state, flatbuffers_message(), [](std::span<const std::uint8_t> from, std::uint32_t &cc) {
        if (!flatbuffers_accepts(from))
            return false;
        cc = flatbuffers::GetRoot<fbcar::ParkingLot>(from.data())->cars()->Get(index_of_the_car)->engine()->cc();
        return true;
    });
}
void flatbuffers_one_member(benchmark::State &state)
{
    read_one_member_of_each_copy(state, flatbuffers_message(), [](std::span<const std::uint8_t> from, std::uint32_t &cc) {
        cc = flatbuffers::GetRoot<fbcar::ParkingLot>(from.data())->cars()->Get(index_of_the_car)->engine()->cc();
        return true;
    });
}
void structs_one_member(benchmark::State &state)
{
    read_one_member_of_each_copy(state, structs_message(), [](std::span<const std::byte> from, std::uint32_t &cc) {
        auto r = cbor::structs::at_path<"$.cars[500].engine.cc">(from, cc);
        return static_cast<bool>(r);
    });
}

constexpr std::size_t distance_of_the_ten_cars = 100;

template <class Byte, class Sum>
void sum_one_member_of_cars_of_each_copy(benchmark::State &state, const std::vector<Byte> &message,
                                         std::size_t distance, Sum sum_of)
{
    const std::vector<std::vector<Byte>> all = copies_of(message);
    std::uint64_t expected = 0;
    for (std::size_t i = 0; i < the_lot().cars.size(); i += distance)
        expected += the_lot().cars.at(i).engine.cc;
    std::uint64_t sum = 0;
    if (!sum_of(std::span<const Byte>{all.front()}, sum) || sum != expected)
        throw std::logic_error("bench: the sum is not the one of the lot");
    for (auto _ : state) {
        for (const std::vector<Byte> &copy : all) {
            if (!sum_of(std::span<const Byte>{copy}, sum)) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            benchmark::DoNotOptimize(sum);
        }
    }
    state.SetItemsProcessed(state.iterations() * static_cast<benchmark::IterationCount>(all.size()));
    state.counters["bytes_of_the_message"] = static_cast<double>(message.size());
    state.counters["copies_of_the_message"] = static_cast<double>(all.size());
}

void schema_one_member_of_every_car(benchmark::State &state)
{
    sum_one_member_of_cars_of_each_copy(state, schema_message(), 1,
#if defined(ARM_SELECTOR)
                                        [](std::span<const std::byte> from, std::uint64_t &sum) {
                                            sum = 0;
                                            auto r = cbor::schema::at_path<ParkingLot, "$.cars[*].engine.cc">(
                                                from, [&sum](std::uint32_t cc) { sum += cc; });
                                            return static_cast<bool>(r);
                                        });
#elif defined(ARM_INDEX)
                                        [](std::span<const std::byte> from, std::uint64_t &sum) {
                                            sum = 0;
                                            const std::size_t count = the_lot().cars.size();
                                            for (std::size_t i = 0; i < count; ++i) {
                                                std::uint32_t cc = 0;
                                                auto r = cbor::schema::at_path<ParkingLot, "$.cars[{}].engine.cc">(from, cc, i);
                                                if (!r) [[unlikely]]
                                                    return false;
                                                sum += cc;
                                            }
                                            return true;
                                        });
#else
                                        [lot = ParkingLot{}](std::span<const std::byte> from, std::uint64_t &sum) mutable {
                                            auto r = cbor::schema::decode(from, lot);
                                            if (!r) [[unlikely]]
                                                return false;
                                            sum = 0;
                                            for (const Car &car : lot.cars)
                                                sum += car.engine.cc;
                                            return true;
                                        });
#endif
}

void structs_one_member_of_every_car(benchmark::State &state)
{
    sum_one_member_of_cars_of_each_copy(state, structs_message(), 1,
#if defined(ARM_SELECTOR)
                                        [](std::span<const std::byte> from, std::uint64_t &sum) {
                                            sum = 0;
                                            auto r = cbor::structs::at_path<"$.cars[*].engine.cc">(
                                                from, [&sum](std::uint32_t cc) { sum += cc; });
                                            return static_cast<bool>(r);
                                        });
#else
                                        [lot = ParkingLot{}](std::span<const std::byte> from, std::uint64_t &sum) mutable {
                                            auto r = cbor::structs::decode(from, lot);
                                            if (!r) [[unlikely]]
                                                return false;
                                            sum = 0;
                                            for (const Car &car : lot.cars)
                                                sum += car.engine.cc;
                                            return true;
                                        });
#endif
}

void structs_one_member_of_ten_cars(benchmark::State &state)
{
    sum_one_member_of_cars_of_each_copy(state, structs_message(), distance_of_the_ten_cars,
#if defined(ARM_SELECTOR)
                                        [](std::span<const std::byte> from, std::uint64_t &sum) {
                                            sum = 0;
                                            auto r = cbor::structs::at_path<"$.cars[0:1000:100].engine.cc">(
                                                from, [&sum](std::uint32_t cc) { sum += cc; });
                                            return static_cast<bool>(r);
                                        });
#else
                                        [](std::span<const std::byte> from, std::uint64_t &sum) {
                                            sum = 0;
                                            const std::size_t count = the_lot().cars.size();
                                            for (std::size_t i = 0; i < count; i += distance_of_the_ten_cars) {
                                                std::uint32_t cc = 0;
                                                auto r = cbor::structs::at_path<"$.cars[{}].engine.cc">(from, cc, i);
                                                if (!r) [[unlikely]]
                                                    return false;
                                                sum += cc;
                                            }
                                            return true;
                                        });
#endif
}

void schema_every_member(benchmark::State &state)
{
    read_every_member_of_each_copy(state, schema_message(), [](std::span<const std::byte> from, ParkingLot &lot) {
        auto r = cbor::schema::decode(from, lot);
        return static_cast<bool>(r);
    });
}
void schema_every_member_unverified(benchmark::State &state)
{
    read_every_member_of_each_copy(state, schema_message(), [](std::span<const std::byte> from, ParkingLot &lot) {
        auto r = cbor::schema::unverified_decode(from, lot);
        return static_cast<bool>(r);
    });
}
void flatbuffers_every_member_verified(benchmark::State &state)
{
    read_every_member_of_each_copy(state, flatbuffers_message(), [](std::span<const std::uint8_t> from, ParkingLot &lot) {
        if (!flatbuffers_accepts(from))
            return false;
        take_every_member(*flatbuffers::GetRoot<fbcar::ParkingLot>(from.data()), lot);
        return true;
    });
}
void flatbuffers_every_member(benchmark::State &state)
{
    read_every_member_of_each_copy(state, flatbuffers_message(), [](std::span<const std::uint8_t> from, ParkingLot &lot) {
        take_every_member(*flatbuffers::GetRoot<fbcar::ParkingLot>(from.data()), lot);
        return true;
    });
}
void structs_every_member(benchmark::State &state)
{
    read_every_member_of_each_copy(state, structs_message(), [](std::span<const std::byte> from, ParkingLot &lot) {
        auto r = cbor::structs::decode(from, lot);
        return static_cast<bool>(r);
    });
}

// The writes: each row writes the lot as many times as the rows above read it, into memory that it uses again.
void schema_write(benchmark::State &state)
{
    const ParkingLot &lot = the_lot();
    const std::size_t count = copies();
    std::vector<std::byte> destination;
    for (auto _ : state) {
        for (std::size_t i = 0; i < count; ++i) {
            destination.clear();
            cbor::schema::encode(destination, lot);
            benchmark::DoNotOptimize(destination.data());
        }
    }
}
void structs_write(benchmark::State &state)
{
    const ParkingLot &lot = the_lot();
    const std::size_t count = copies();
    std::vector<std::byte> destination;
    for (auto _ : state) {
        for (std::size_t i = 0; i < count; ++i) {
            destination.clear();
            cbor::structs::encode(destination, lot);
            benchmark::DoNotOptimize(destination.data());
        }
    }
}
void flatbuffers_write(benchmark::State &state)
{
    const std::size_t count = copies();
    flatbuffers::FlatBufferBuilder builder;
    builder.ForceDefaults(true);
    for (auto _ : state) {
        for (std::size_t i = 0; i < count; ++i) {
            builder.Clear();
            write_the_lot_with_flatbuffers(builder);
            benchmark::DoNotOptimize(builder.GetBufferPointer());
        }
    }
}

BENCHMARK(schema_write);
BENCHMARK(structs_write);
BENCHMARK(flatbuffers_write);
BENCHMARK(schema_one_member);
BENCHMARK(schema_one_member_unverified);
BENCHMARK(flatbuffers_one_member_verified);
BENCHMARK(flatbuffers_one_member);
BENCHMARK(structs_one_member);
BENCHMARK(schema_one_member_of_every_car);
BENCHMARK(structs_one_member_of_every_car);
BENCHMARK(structs_one_member_of_ten_cars);
BENCHMARK(schema_every_member);
BENCHMARK(schema_every_member_unverified);
BENCHMARK(flatbuffers_every_member_verified);
BENCHMARK(flatbuffers_every_member);
BENCHMARK(structs_every_member);

}

namespace
{
BENCHMARK(memory_probe)->Name("memory_probe_after");
}

BENCHMARK_MAIN();
