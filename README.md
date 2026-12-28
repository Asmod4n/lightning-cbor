# lightning-cbor

A header-only C++23 library that reads and writes CBOR ([RFC 8949](https://www.rfc-editor.org/rfc/rfc8949))
directly into plain C++ types. There is no document object in the middle and no recursion. The library itself
allocates nothing: only the containers of your types allocate.

Version 0.1.0. The API can still change before 1.0.

## The three parts

| Part | What it does |
|---|---|
| `cbor::structs` | A struct is a CBOR map with the names of its members as keys. It writes the preferred serialization and reads CBOR from any encoder. |
| `cbor::structs::at_path` | A JSONPath query ([RFC 9535](https://www.rfc-editor.org/rfc/rfc9535)) reads items out of a message without decoding the whole message. |
| `cbor::schema` | Two programs that share a struct exchange it as CBOR with fixed widths. Each member of fixed size stands at a place that is known at compile time. Members of dynamic size, such as strings and vectors, stand at the end behind a table of their places. |

## Example

```cpp
#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>

#include <cstdint>
#include <optional>
#include <print>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

struct sensor {
    std::uint32_t id;
    std::string name;
    std::vector<double> readings;
    std::vector<std::string> places;
    std::optional<std::string> unit;
};

struct sample {
    std::uint32_t sensor;
    std::int64_t time;
    double value;
};
CBOR_DEFINE_TYPE(sample, 40100);

int main()
{
    const sensor boiler{7, "boiler", {71.5, 72.25}, {"cellar", "house 3"}, "celsius"};
    std::vector<std::byte> written_bytes;
    cbor::structs::encode(written_bytes, boiler);
    const std::vector<std::byte> message = std::move(written_bytes);

    sensor read{};
    const cbor::decode_result result = cbor::structs::decode(message, read);
    if (!result) {
        std::println("no sensor: error {} at byte {}", std::to_underlying(result.ec), result.offset);
        return 1;
    }
    std::println("{} {} has {} readings", read.id, read.name, read.readings.size());

    // The view points into the message and copies nothing, so the message is const and lives longer.
    std::string_view building;
    const cbor::decode_result found = cbor::structs::at_path<"$.places[1]">(message, building);
    if (!found)
        return 1;
    std::println("the sensor stands in {}", building);

    const sample written{7, 1766102400, 72.25};
    std::vector<std::byte> record;
    cbor::schema::encode(record, written);
    std::int64_t time = 0;
    const cbor::decode_result at = cbor::schema::at_path<"$.time", sample>(record, time);
    if (!at)
        return 1;
    std::println("the sample was taken at {}", time);
    return 0;
}
```

In `cbor::schema`, every struct names a CBOR tag number with `CBOR_DEFINE_TYPE`. In `cbor::structs`, a tag is
optional.

This is `test/install/example.cpp`. `test/install.sh` builds it against the installed library and runs it.

## Requirements

- GCC 15 or Clang 21 at C++23. The library reads the members of an aggregate with
  [Boost.PFR](https://github.com/boostorg/pfr). An unchanged copy of its version 1.93.0 stands in `third_party/pfr`, and
  the CMake target uses it, so you need no Boost.
- GCC 16 at C++26 with `-freflection` reads the members by reflection, and Boost.PFR is not needed.
- A class that is not an aggregate lists its members: `CBOR_DEFINE_TYPE_MEMBERS(type, tag, member...)`.

## Use from CMake

```cmake
find_package(lightning-cbor 0.1 REQUIRED)
target_link_libraries(your_target PRIVATE lightning-cbor::cbor)
```

`add_subdirectory` and `FetchContent` give the same target. The options are:

| Option | Effect |
|---|---|
| `WITH_GMP` | The `mpz_class` of GMP is a data item. |

### More checks: a hardened build

The library always checks a message that it reads. A program that wants more checks turns on the hardening of its
platform:

| Platform | Switch |
|---|---|
| the C library | `-D_FORTIFY_SOURCE=3`. The GCC of Ubuntu sets it by itself in each build with optimization. |
| libstdc++ | `-D_GLIBCXX_ASSERTIONS`, or `-fhardened` of GCC |
| libc++ | `-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST` or a stronger mode |
| MSVC | `/D_MSVC_STL_HARDENING=1` (not tested) |

With one of them, this library checks that each `std::u8string` is UTF-8 when it is read and written. With a switch
of the standard library, that library also checks each index of a container. The check of UTF-8 needs [simdutf](https://github.com/simdutf/simdutf) from your system,
for example the package `libsimdutf-dev`. CMake finds it. Where it is missing, the compiler gives a warning. libstdc++
turns its checks on by itself in a build with no optimization; such a build checks UTF-8 too where simdutf is there,
and gives no warning where it is not.

## Errors

A read returns a `cbor::decode_result` with the place of the error and a `cbor::errc`. An error in the input is
a value and never an exception. A write into a span returns a `cbor::encode_result` with `errc::value_too_large`
when the span is too small. A write throws `std::invalid_argument` for a value that CBOR cannot hold, such as a
`std::variant` with no value or a date that is not in the calendar, and `cbor::schema` throws
`std::length_error` for an item longer than a `std::uint32_t` counts. The doc comment of each `encode` names
its exceptions. A use of the library that is wrong does not compile where the compiler can see it. For example,
a `std::string_view` is read only from a message that the program declared `const`, or from a view such as a
`std::span`. The view is valid as long as the bytes live and do not change.

## Input from outside

The library checks every count and every bound against the bytes that are left. A count in the input reserves
memory only for as many elements as those bytes can hold. Two limits stay with the user:

- A container of elements that are large in memory and small on the wire takes that factor more memory than the
  input has bytes.
- A `std::unordered_map` and a `std::unordered_set` hash the keys of the peer with their own hash. Give them a
  keyed hash for input from outside.

The decoders are fuzzed with libFuzzer (`test/fuzz`). The library is checked against ten other CBOR libraries:
cbor-x, cbor2, ciborium, fxamacker/cbor, jsoncons, libcbor, node-cbor, QCBOR, the Ruby cbor gem and TinyCBOR.

## License

Apache License 2.0. See `LICENSE`.
