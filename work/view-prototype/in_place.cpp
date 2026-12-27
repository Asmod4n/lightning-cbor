// An internal comparison of reads that copy nothing: every member of every car of the car sales message is read where
// it lies, a text as a std::string_view, and goes into one sum. No std::string and no std::vector of cars is filled.
// flat: the accessors of FlatBuffers. at_path: one call of cbor::schema::at_path for each member, with the index of
// the car. walk: one call of cbor::schema::at_path with the wildcard selector; the function takes each car as a struct
// whose texts are views. decode: cbor::schema::decode into a std::vector of such structs. Each row stands twice, with
// and with no check.
#include </bench/function/carsales.cpp>

#include <string_view>

namespace carsales
{
struct ViewedCar {
    std::string_view make;
    std::string_view model;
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
};
struct ViewedLot {
    std::vector<ViewedCar> cars;
};
} // namespace carsales
CBOR_DEFINE_TYPE(carsales::ViewedCar, 2003);
CBOR_DEFINE_TYPE(carsales::ViewedLot, 2004);

namespace
{
using carsales::ViewedCar;
using carsales::ViewedLot;

std::uint64_t part(std::string_view text)
{
    return text.size() + static_cast<unsigned char>(text.back());
}
template <class T>
    requires std::is_arithmetic_v<T>
std::uint64_t part(T number)
{
    return static_cast<std::uint64_t>(static_cast<std::int64_t>(number));
}

template <class C> std::uint64_t sum_of_the_car(const C &car)
{
    std::uint64_t sum = part(std::string_view{car.make}) + part(std::string_view{car.model}) + part(car.color) +
                        part(car.seats) + part(car.doors) + part(car.length) + part(car.width) + part(car.height) +
                        part(car.weight) + part(car.engine.horsepower) + part(car.engine.cylinders) +
                        part(car.engine.cc) + part(car.engine.uses_gas) + part(car.engine.uses_electric) +
                        part(car.fuel_capacity) + part(car.fuel_level) + part(car.has_power_windows) +
                        part(car.has_power_steering) + part(car.has_cruise_control) + part(car.cup_holders) +
                        part(car.has_nav_system);
    for (const Wheel &wheel : car.wheels)
        sum += part(wheel.diameter) + part(wheel.air_pressure) + part(wheel.snow_tires);
    return sum;
}

template <class C> std::uint64_t sum_of_the_flat_car(const C &car)
{
    const auto &engine = *car.engine();
    std::uint64_t sum = part(car.make()->string_view()) + part(car.model()->string_view()) + part(car.color()) +
                        part(car.seats()) + part(car.doors()) + part(car.length()) + part(car.width()) +
                        part(car.height()) + part(car.weight()) + part(engine.horsepower()) +
                        part(engine.cylinders()) + part(engine.cc()) + part(engine.uses_gas()) +
                        part(engine.uses_electric()) + part(car.fuel_capacity()) + part(car.fuel_level()) +
                        part(car.has_power_windows()) + part(car.has_power_steering()) +
                        part(car.has_cruise_control()) + part(car.cup_holders()) + part(car.has_nav_system());
    for (const auto *wheel : *car.wheels())
        sum += part(wheel->diameter()) + part(wheel->air_pressure()) + part(wheel->snow_tires());
    return sum;
}

template <class Byte, class Sum>
void sum_of_each_copy(benchmark::State &state, const std::vector<Byte> &message, Sum sum_of)
{
    const std::vector<std::vector<Byte>> all = copies_of(message);
    std::uint64_t expected = 0;
    for (const Car &car : the_lot().cars)
        expected += sum_of_the_car(car);
    std::uint64_t sum = 0;
    for (auto _ : state)
        for (const std::vector<Byte> &copy : all) {
            sum = 0;
            if (!sum_of(std::span<const Byte>{copy}, sum)) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            benchmark::DoNotOptimize(sum);
        }
    if (sum != expected)
        throw std::logic_error("bench: the sum is not the one of the lot");
}

template <bool is_checked> void flat_in_place(benchmark::State &state)
{
    sum_of_each_copy(state, flatbuffers_message(), [](std::span<const std::uint8_t> from, std::uint64_t &sum) {
        if constexpr (is_checked)
            if (!flatbuffers_accepts(from)) [[unlikely]]
                return false;
        for (const auto *car : *flatbuffers::GetRoot<fbcar::ParkingLot>(from.data())->cars())
            sum += sum_of_the_flat_car(*car);
        return true;
    });
}

template <bool is_checked, class M, cbor::path_expression path>
bool add_the_member(std::span<const std::byte> from, std::size_t index, std::uint64_t &sum)
{
    M member{};
    const cbor::decode_result result = [&] {
        if constexpr (is_checked)
            return cbor::schema::at_path<path, ParkingLot>(from, member, index);
        else
            return cbor::schema::unverified_at_path<path, ParkingLot>(from, member, index);
    }();
    if (!result) [[unlikely]]
        return false;
    sum += part(member);
    return true;
}

template <bool is_checked> void schema_at_path(benchmark::State &state)
{
    sum_of_each_copy(state, schema_message(), [](std::span<const std::byte> from, std::uint64_t &sum) {
        const std::size_t count = the_lot().cars.size();
        constexpr std::size_t count_of_wheels = 4;
        using text = std::string_view;
        using u8 = std::uint8_t;
        using u16 = std::uint16_t;
        using u32 = std::uint32_t;
        for (std::size_t i = 0; i < count; ++i) {
            const bool all = add_the_member<is_checked, text, "$.cars[{}].make">(from, i, sum) &&
                             add_the_member<is_checked, text, "$.cars[{}].model">(from, i, sum) &&
                             add_the_member<is_checked, u8, "$.cars[{}].color">(from, i, sum) &&
                             add_the_member<is_checked, u8, "$.cars[{}].seats">(from, i, sum) &&
                             add_the_member<is_checked, u8, "$.cars[{}].doors">(from, i, sum) &&
                             add_the_member<is_checked, u16, "$.cars[{}].length">(from, i, sum) &&
                             add_the_member<is_checked, u16, "$.cars[{}].width">(from, i, sum) &&
                             add_the_member<is_checked, u16, "$.cars[{}].height">(from, i, sum) &&
                             add_the_member<is_checked, u32, "$.cars[{}].weight">(from, i, sum) &&
                             add_the_member<is_checked, u16, "$.cars[{}].engine.horsepower">(from, i, sum) &&
                             add_the_member<is_checked, u8, "$.cars[{}].engine.cylinders">(from, i, sum) &&
                             add_the_member<is_checked, u32, "$.cars[{}].engine.cc">(from, i, sum) &&
                             add_the_member<is_checked, bool, "$.cars[{}].engine.uses_gas">(from, i, sum) &&
                             add_the_member<is_checked, bool, "$.cars[{}].engine.uses_electric">(from, i, sum) &&
                             add_the_member<is_checked, float, "$.cars[{}].fuel_capacity">(from, i, sum) &&
                             add_the_member<is_checked, float, "$.cars[{}].fuel_level">(from, i, sum) &&
                             add_the_member<is_checked, bool, "$.cars[{}].has_power_windows">(from, i, sum) &&
                             add_the_member<is_checked, bool, "$.cars[{}].has_power_steering">(from, i, sum) &&
                             add_the_member<is_checked, bool, "$.cars[{}].has_cruise_control">(from, i, sum) &&
                             add_the_member<is_checked, u8, "$.cars[{}].cup_holders">(from, i, sum) &&
                             add_the_member<is_checked, bool, "$.cars[{}].has_nav_system">(from, i, sum);
            if (!all) [[unlikely]]
                return false;
            for (std::size_t w = 0; w < count_of_wheels; ++w) {
                Wheel wheel{};
                const cbor::decode_result result = [&] {
                    if constexpr (is_checked)
                        return cbor::schema::at_path<"$.cars[{}].wheels[{}]", ParkingLot>(from, wheel, i, w);
                    else
                        return cbor::schema::unverified_at_path<"$.cars[{}].wheels[{}]", ParkingLot>(from, wheel, i, w);
                }();
                if (!result) [[unlikely]]
                    return false;
                sum += part(wheel.diameter) + part(wheel.air_pressure) + part(wheel.snow_tires);
            }
        }
        return true;
    });
}

template <bool is_checked> void schema_walk(benchmark::State &state)
{
    sum_of_each_copy(state, schema_message(), [](std::span<const std::byte> from, std::uint64_t &sum) {
        const auto add = [&sum](const ViewedCar &car) { sum += sum_of_the_car(car); };
        const cbor::decode_result result = [&] {
            if constexpr (is_checked)
                return cbor::schema::at_path<"$.cars[*]", ViewedLot>(from, add);
            else
                return cbor::schema::unverified_at_path<"$.cars[*]", ViewedLot>(from, add);
        }();
        return static_cast<bool>(result);
    });
}

template <class Lot, bool is_checked> void schema_decode_and_sum(benchmark::State &state)
{
    sum_of_each_copy(state, schema_message(),
                     [lot = Lot{}](std::span<const std::byte> from, std::uint64_t &sum) mutable {
                         const cbor::decode_result result = [&] {
                             if constexpr (is_checked)
                                 return cbor::schema::decode(from, lot);
                             else
                                 return cbor::schema::unverified_decode(from, lot);
                         }();
                         if (!result) [[unlikely]]
                             return false;
                         for (const auto &car : lot.cars)
                             sum += sum_of_the_car(car);
                         return true;
                     });
}

// The prototype of a view of one item: it holds the bytes of the item, and it copies nothing. When it is made, one
// compare checks the bounds and the layout of the whole fixed part. After that, a member of a fixed size is one load
// from a place that the compiler knows, and a text or a std::vector is found through its entry in the jump table.
using item_bytes = std::span<const std::byte>;
template <class T, bool is_checked> class view_of
{
    static constexpr std::size_t size = cbor::detail::size_of_the_fixed_part<T>();
    item_bytes item;

  public:
    bool take(item_bytes from)
    {
        if (from.size() < size) [[unlikely]]
            return false;
        item = from;
        if constexpr (is_checked)
            return cbor::detail::the_layout_is_the_one_of<T>(from.template first<size>());
        else
            return true;
    }
    template <std::size_t I> auto fixed() const
    {
        cbor::detail::type_of_member<I, T> member{};
        cbor::detail::load<cbor::detail::type_of_member<I, T>, cbor::detail::offset_of_the_member<T, I>()>(
            item.template first<size>(), member);
        return member;
    }
    template <std::size_t I> item_bytes dynamic() const
    {
        constexpr std::size_t offset = cbor::detail::offset_of_the_member<T, I>();
        const auto entry = cbor::detail::part<offset, cbor::detail::size_of_an_offset>(item.template first<size>());
        return cbor::detail::bytes_from(item, cbor::detail::argument_after_the_head_at<std::uint32_t, 0>(entry));
    }
};

template <bool is_checked> CBOR_ALWAYS_INLINE inline bool add_the_text(item_bytes from, std::uint64_t &sum)
{
    std::string_view text;
    cbor::detail::no_report report;
    if (!cbor::detail::read_schema<is_checked>(cbor::detail::start_at(from), text, from, report)) [[unlikely]]
        return false;
    sum += part(text);
    return true;
}

// Calls `each` with the bytes of each element of a std::vector whose elements or entries take `size_of_one` bytes.
template <class Vector, std::size_t size_of_one, bool is_checked, class Each>
bool for_each_element(item_bytes from, Each each)
{
    constexpr auto heads = cbor::detail::heads_up_to_the_count_of<Vector>;
    constexpr std::size_t size = heads.size() + sizeof(std::uint32_t);
    if (from.size() < size || !cbor::detail::starts_with_the_heads<is_checked, heads, size>(from)) [[unlikely]]
        return false;
    const std::uint64_t count =
        cbor::detail::argument_after_the_head_at<std::uint32_t, size - cbor::detail::size_of_an_offset>(
            from.template first<size>());
    if ((from.size() - size) / size_of_one < count) [[unlikely]]
        return false;
    item_bytes rest = from.subspan(size);
    for (std::uint64_t i = 0; i < count; ++i) {
        if (!each(rest.template first<size_of_one>())) [[unlikely]]
            return false;
        rest = rest.template subspan<size_of_one>();
    }
    return true;
}

template <bool is_checked> bool add_the_car(const view_of<Car, is_checked> &car, std::uint64_t &sum)
{
    const Engine engine = car.template fixed<10>();
    sum += part(car.template fixed<2>()) + part(car.template fixed<3>()) + part(car.template fixed<4>()) +
           part(car.template fixed<6>()) + part(car.template fixed<7>()) + part(car.template fixed<8>()) +
           part(car.template fixed<9>()) + part(engine.horsepower) + part(engine.cylinders) + part(engine.cc) +
           part(engine.uses_gas) + part(engine.uses_electric) + part(car.template fixed<11>()) +
           part(car.template fixed<12>()) + part(car.template fixed<13>()) + part(car.template fixed<14>()) +
           part(car.template fixed<15>()) + part(car.template fixed<16>()) + part(car.template fixed<17>());
    using wheels = std::vector<Wheel>;
    return add_the_text<is_checked>(car.template dynamic<0>(), sum) &&
           add_the_text<is_checked>(car.template dynamic<1>(), sum) &&
           for_each_element<wheels, cbor::detail::size_of_an_element<wheels>(), is_checked>(
               car.template dynamic<5>(), [&sum](auto bytes) {
                   Wheel wheel{};
                   cbor::detail::no_report report;
                   if (!cbor::detail::load_the_fixed_part<is_checked>(bytes, wheel, item_bytes{bytes}, report)) [[unlikely]]
                       return false;
                   sum += part(wheel.diameter) + part(wheel.air_pressure) + part(wheel.snow_tires);
                   return true;
               });
}

template <bool is_checked> void schema_view(benchmark::State &state)
{
    sum_of_each_copy(state, schema_message(), [](item_bytes from, std::uint64_t &sum) {
        view_of<ParkingLot, is_checked> lot;
        if (!lot.take(from)) [[unlikely]]
            return false;
        const item_bytes cars = lot.template dynamic<0>();
        std::uint64_t sum_here = 0;
        const bool all = for_each_element<std::vector<Car>, cbor::detail::size_of_an_offset, is_checked>(
            cars, [&sum_here, cars](auto entry) {
                if constexpr (is_checked)
                    if (cbor::detail::byte_at<0>(entry) != cbor::detail::head_of<std::uint32_t>()) [[unlikely]]
                        return false;
                view_of<Car, is_checked> car;
                return car.take(cbor::detail::bytes_from(
                           cars, cbor::detail::argument_after_the_head_at<std::uint32_t, 0>(entry))) &&
                       add_the_car<is_checked>(car, sum_here);
            });
        sum = sum_here;
        return all;
    });
}

// The form of the owner: a plain struct whose members are values and views, and nothing else. A list is a view of the
// standard library too: std::views::iota | std::views::transform over the bytes, and each element is read when the
// loop asks for it. The one thing that C++ has no type for is the function that turns the bytes into the element.
template <class Element, class Read> auto list_in_place(item_bytes list, std::uint64_t count, Read read)
{
    return std::views::iota(std::uint64_t{0}, count) |
           std::views::transform([list, read](std::uint64_t i) -> Element { return read(list, i); });
}

template <class Vector, std::size_t size_of_one> std::uint64_t count_in_place(item_bytes list)
{
    constexpr std::size_t size = cbor::detail::heads_up_to_the_count_of<Vector>.size() + sizeof(std::uint32_t);
    if (list.size() < size) [[unlikely]]
        throw std::logic_error("bench: a list ends too early");
    const std::uint64_t count =
        cbor::detail::argument_after_the_head_at<std::uint32_t, size - cbor::detail::size_of_an_offset>(
            list.template first<size>());
    if ((list.size() - size) / size_of_one < count) [[unlikely]]
        throw std::logic_error("bench: a list ends too early");
    return count;
}

struct read_a_wheel {
    Wheel operator()(item_bytes list, std::uint64_t i) const
    {
        using wheels = std::vector<Wheel>;
        constexpr std::size_t size = cbor::detail::heads_up_to_the_count_of<wheels>.size() + sizeof(std::uint32_t);
        constexpr std::size_t size_of_one = cbor::detail::size_of_an_element<wheels>();
        Wheel wheel{};
        cbor::detail::load<Wheel, 0>(list.subspan(size + i * size_of_one).template first<size_of_one>(), wheel);
        return wheel;
    }
};
using wheels_in_place = decltype(list_in_place<Wheel>(item_bytes{}, std::uint64_t{0}, read_a_wheel{}));

struct CarOfViews {
    std::string_view make;
    std::string_view model;
    std::uint8_t color;
    std::uint8_t seats;
    std::uint8_t doors;
    wheels_in_place wheels;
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
};

CBOR_ALWAYS_INLINE inline std::string_view text_in_place(item_bytes from)
{
    std::string_view text;
    cbor::detail::no_report report;
    if (!cbor::detail::read_schema<false>(cbor::detail::start_at(from), text, from, report)) [[unlikely]]
        throw std::logic_error("bench: a text ends too early");
    return text;
}

struct read_a_car {
    CBOR_ALWAYS_INLINE CarOfViews operator()(item_bytes list, std::uint64_t i) const
    {
        constexpr std::size_t size =
            cbor::detail::heads_up_to_the_count_of<std::vector<Car>>.size() + sizeof(std::uint32_t);
        const auto entry =
            list.subspan(size + i * cbor::detail::size_of_an_offset).template first<cbor::detail::size_of_an_offset>();
        view_of<Car, false> car;
        if (!car.take(cbor::detail::bytes_from(list, cbor::detail::argument_after_the_head_at<std::uint32_t, 0>(entry))))
            [[unlikely]]
            throw std::logic_error("bench: a car ends too early");
        using wheels = std::vector<Wheel>;
        const item_bytes bytes_of_the_wheels = car.template dynamic<5>();
        return {text_in_place(car.template dynamic<0>()),
                text_in_place(car.template dynamic<1>()),
                car.template fixed<2>(),
                car.template fixed<3>(),
                car.template fixed<4>(),
                list_in_place<Wheel>(
                    bytes_of_the_wheels,
                    count_in_place<wheels, cbor::detail::size_of_an_element<wheels>()>(bytes_of_the_wheels),
                    read_a_wheel{}),
                car.template fixed<6>(),
                car.template fixed<7>(),
                car.template fixed<8>(),
                car.template fixed<9>(),
                car.template fixed<10>(),
                car.template fixed<11>(),
                car.template fixed<12>(),
                car.template fixed<13>(),
                car.template fixed<14>(),
                car.template fixed<15>(),
                car.template fixed<16>(),
                car.template fixed<17>()};
    }
};

void schema_struct_of_views(benchmark::State &state)
{
    sum_of_each_copy(state, schema_message(), [](item_bytes from, std::uint64_t &sum) {
        view_of<ParkingLot, false> lot;
        if (!lot.take(from)) [[unlikely]]
            return false;
        const item_bytes bytes_of_the_cars = lot.template dynamic<0>();
        const auto cars = list_in_place<CarOfViews>(
            bytes_of_the_cars, count_in_place<std::vector<Car>, cbor::detail::size_of_an_offset>(bytes_of_the_cars),
            read_a_car{});
        std::uint64_t sum_here = 0;
        for (const CarOfViews &car : cars)
            sum_here += sum_of_the_car(car);
        sum = sum_here;
        return true;
    });
}

BENCHMARK(schema_struct_of_views)->Name("sum_schema_struct_of_views_unverified");
BENCHMARK(schema_view<true>)->Name("sum_schema_view");
BENCHMARK(schema_view<false>)->Name("sum_schema_view_unverified");
BENCHMARK(flat_in_place<true>)->Name("sum_flat");
BENCHMARK(flat_in_place<false>)->Name("sum_flat_unverified");
BENCHMARK(schema_at_path<true>)->Name("sum_schema_at_path");
BENCHMARK(schema_at_path<false>)->Name("sum_schema_at_path_unverified");
BENCHMARK(schema_walk<true>)->Name("sum_schema_walk");
BENCHMARK(schema_walk<false>)->Name("sum_schema_walk_unverified");
BENCHMARK(schema_decode_and_sum<ViewedLot, true>)->Name("sum_schema_decode_views");
BENCHMARK(schema_decode_and_sum<ViewedLot, false>)->Name("sum_schema_decode_views_unverified");
BENCHMARK(schema_decode_and_sum<ParkingLot, true>)->Name("sum_schema_decode");
BENCHMARK(schema_decode_and_sum<ParkingLot, false>)->Name("sum_schema_decode_unverified");
} // namespace
