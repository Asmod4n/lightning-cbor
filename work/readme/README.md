# lightning-cbor

A C++ library that reads and writes CBOR ([RFC 8949](https://www.rfc-editor.org/rfc/rfc8949)) directly into
your own types.

We test the API in real programs. It can still change once. After that comes the first release.

## Which API do I need?

| | `cbor::structs` | `cbor::schema` |
|---|---|---|
| Use it for | any CBOR, from any library | two programs that share the struct |
| On the wire | a map with the names of the members | a tag and an array with a fixed layout |
| Speed | to be measured | to be measured |
| Size: a time and two numbers | 29 bytes | 28 bytes |
| Size: a number and three texts | 46 bytes | 58 bytes |
| Memory | only your own containers | only your own containers |

| Also there | Use it for |
|---|---|
| `at_path` | read one value and do not decode the rest |
| `cbor::data_item` | hold a value of any kind, when you do not know its type |
| `cbor::owning` | keep a message together with the texts that point into it |
| `parse_edn`, `diagnose` | turn text or JSON into CBOR, and CBOR into text |

## Install

With CMake and `FetchContent`:

```cmake
include(FetchContent)
FetchContent_Declare(lightning-cbor
    GIT_REPOSITORY https://github.com/Asmod4n/lightning-cbor
    GIT_TAG v0.1.0)
FetchContent_MakeAvailable(lightning-cbor)
target_link_libraries(your_target PRIVATE lightning-cbor::cbor)
```

An installed copy is found with `find_package(lightning-cbor 0.1 REQUIRED)`.

| Supported compiler | Standard |
|---|---|
| GCC 16 | C++26 with `-freflection` |
| GCC 15 | C++23 |
| Clang 21 | C++23 |

You need no other library. The option `WITH_GMP` reads and writes the `mpz_class` of GMP.

## Examples

Each example starts with the declaration of its functions. **Everything is `const` but the object that the function
writes to.** So an argument without `const` is an output.

### Read and write any CBOR

```cpp
const encode_result encode(std::vector<std::byte> &destination, const T &value);
const decode_result decode(const std::vector<std::byte> &encoded, T &value);
```

| Parameter | Meaning |
|---|---|
| `destination` | Output. The bytes of `value` are appended. |
| `encoded` | The message. Any contiguous range of bytes works, such as a `std::span`. |
| `value` | `encode` reads it. For `decode` it is the output. |

The message:

```
{"id": 7, "name": "boiler", "places": ["cellar", "house 3"]}
```

```cpp
#include <cbor/structs.hpp>

struct sensor {
    std::uint32_t id;
    std::pmr::string name;
    std::pmr::vector<std::pmr::string> places;
};

const sensor boiler{7, "boiler", {"cellar", "house 3"}};
std::vector<std::byte> message;
cbor::structs::encode(message, boiler);

// What is read takes at most these 4096 bytes. A message that needs more throws std::bad_alloc.
constexpr std::size_t memory_limit = 4096;
std::array<std::byte, memory_limit> block{};
std::pmr::monotonic_buffer_resource memory{block.data(), block.size(), std::pmr::null_memory_resource()};

sensor read{0, std::pmr::string{&memory}, std::pmr::vector<std::pmr::string>{&memory}};
const auto result = cbor::structs::decode(message, read);
if (result)
    std::println("{}: {}", read.id, std::string_view{read.name}); // 7: boiler
```

`std::string` and `std::vector` work the same way, with no limit.

### The fastest way: two programs that share a struct

```cpp
const encode_result encode(std::vector<std::byte> &destination, const T &value);
const decode_result decode(const std::vector<std::byte> &encoded, T &value);
```

The parameters are those of `cbor::structs`. The message:

```
40100([7_2, DT'2026-12-31T12:00:00Z', 72.25_3])
```

```cpp
#include <cbor/chrono.hpp>
#include <cbor/schema.hpp>

struct sample {
    std::uint32_t sensor;
    std::chrono::sys_seconds time;
    double value;
};
CBOR_DEFINE_TYPE(sample, 40100);

using namespace std::chrono_literals;
const std::chrono::sys_seconds noon = std::chrono::sys_days{2026y / 12 / 31} + 12h;

std::vector<std::byte> record;
cbor::schema::encode(record, sample{7, noon, 72.25});

sample copy;
const auto done = cbor::schema::decode(record, copy);
if (done)
    std::println("{}: {}", copy.time, copy.value); // 2026-12-31 12:00:00: 72.25
```

40100 is the CBOR tag number of the type. `_2` means that the number stands in 4 bytes, and `_3` in 8 bytes. `DT'...'`
is a time, and its seconds always stand in 8 bytes. So each member of fixed size stands at a place that is known at
compile time.

### Read one value and not the rest

```cpp
const decode_result at_path<path>(const std::vector<std::byte> &encoded, T &value, const Indices... indices);
const decode_result at_path(const std::vector<std::byte> &encoded, T &value, const std::string_view path);
```

| Parameter | Meaning |
|---|---|
| `path` | The place of the value, as a JSONPath query ([RFC 9535](https://www.rfc-editor.org/rfc/rfc9535)). The first form checks it at compile time. The second form is for a path that your program knows at run time only; `cbor::structs` has it. |
| `encoded` | The message. |
| `value` | Output. The one value that the path names. |
| `indices` | One index for each `{}` in the path. |

```cpp
#include <cbor/path.hpp>

std::string second;
const auto found = cbor::structs::at_path<"$.places[1]">(message, second);
if (found)
    std::println("{}", second); // house 3

std::chrono::sys_seconds time;
const auto at = cbor::schema::at_path<"$.time", sample>(record, time);
if (at)
    std::println("{}", time); // 2026-12-31 12:00:00
```

### Read a value of any kind

```cpp
const decode_result diagnose(std::string &text, const std::vector<std::byte> &encoded);
```

| Parameter | Meaning |
|---|---|
| `text` | Output. The value is appended as text. |
| `encoded` | The message, or a `cbor::data_item` of it. |

```cpp
#include <cbor/edn.hpp>

const std::vector<std::byte> input = message;
std::map<std::string, cbor::data_item<std::byte>> anything;
const auto known = cbor::structs::decode(input, anything);
if (known) {
    std::string text;
    const auto shown = cbor::diagnose(text, anything["places"]);
    if (shown)
        std::println("{}", text); // ["cellar", "house 3"]
}
```

### Turn text or JSON into CBOR

```cpp
const decode_result parse_edn(std::vector<std::byte> &message, const std::string_view text);
```

| Parameter | Meaning |
|---|---|
| `message` | Output. The CBOR is appended. |
| `text` | The diagnostic notation of CBOR. JSON is a part of it. |

```cpp
std::vector<std::byte> from_text;
const auto parsed = cbor::parse_edn(from_text, R"({"id": 7, "name": "boiler", "places": []})");
```

`cbor::edn_stream_parser` does the same for text that comes in blocks, such as from a pipe.

### Read text without copying it

```cpp
const decode_result decode(cbor::owning<T> &both);
```

| Parameter | Meaning |
|---|---|
| `both` | The message, and the `T` that points into it. The message goes in, the value is the output. |

```cpp
struct label {
    std::string_view name;
};

cbor::owning<label> kept{std::move(message)};
const auto taken = cbor::structs::decode(kept);
if (taken)
    std::println("{}", kept->name); // boiler
```

### Handle an error

```cpp
if (!result)
    std::println("{} at byte {}", std::error_code{result.ec}.message(), result.offset);
```

Every read gives such a result. The page [Errors](ERRORS.md) lists every kind of error and what to do.

## Interop

The library is tested against ten other CBOR libraries. They read what it wrote, and it reads what they wrote.
jsoncons only reads. The test stands in [`interop/`](interop/run.py).

| Language | Libraries |
|---|---|
| C, C++ | [libcbor](interop/libcbor), [QCBOR](interop/qcbor), [TinyCBOR](interop/tinycbor), [jsoncons](interop/jsoncons) |
| Go, Rust | [fxamacker/cbor](interop/fxamacker-cbor), [ciborium](interop/ciborium) |
| JavaScript | [cbor-x](interop/cbor-x), [node-cbor](interop/node-cbor) |
| Python, Ruby | [cbor2](interop/cbor2), [ruby-cbor](interop/ruby-cbor) |

## Compared with other C++ libraries

What each library does with its defaults, tried with the same messages:

| | lightning-cbor | Glaze 9.1.0 | jsoncons 1.5.0 | nlohmann/json 3.11.3 |
|---|:-:|:-:|:-:|:-:|
| Reads a struct with no macro | ✅ | ✅ | ❌ | ❌ |
| Refuses a key that stands twice | ✅ | ❌ | ❌ | ❌ |
| Refuses a message with a missing member | ✅ | ❌ | ✅ | ✅ |
| Refuses a number that does not fit | ✅ | ✅ | ❌ | ❌ |
| Refuses a key that the struct does not have | ❌ | ✅ | ❌ | ❌ |
| Reads a struct of numbers with no heap | ✅ | ✅ | ❌ | ❌ |
| Reads typed arrays (RFC 8746) | ✅ | ✅ | ✅ | ❌ |
| Reads one value by a path checked at compile time | ✅ | ❌ | ❌ | ❌ |
| Reads JSON too | ✅ | ✅ | ✅ | ✅ |
| Writes JSON too | ❌ | ✅ | ✅ | ✅ |

The times of all four: to be measured.

## How we measure

A stable result is worth more to us than a high one. We compare before with after, and one library with another. So
we give ratios and not times.

- **The data fits into the level 1 cache.** A benchmark that reads RAM on a shared machine measures the neighbours. The
  price: a program that reads from RAM is slower than these loops.
- **Everything runs in turns.** We compare only what ran in the same round, and we take the median.
- **The same code runs against itself.** If the two differ, the machine is the reason.
- **A result that is not stable is marked as not reliable.** Every single time stands in
  [`bench/results`](bench/results), also the bad ones.

## Input from outside

A peer can send anything. The library checks each length, each count and each type. These things stay with you:

- **Memory.** A container can need more memory than the message has bytes. Limit the size of the input, or read into
  `std::pmr` containers with a limit, as the first example does. Where the memory ends, `std::bad_alloc` is thrown.
  Catch it, or the process ends.
- **Hashes.** A `std::unordered_map` and a `std::unordered_set` hash the keys of the peer. Give them a keyed hash.
- **Views.** A `std::string_view` points into the message. Keep the message as long as the view, and do not change
  it. `cbor::owning` keeps both together.
- **The output of `encode`.** Never encode into a message that a view still points into. Copy the message first.

The functions with `unverified` in their name check less. Use them only for a peer that you trust.

The library works with exceptions and with `-fno-exceptions`. Without them, the process ends where one would be thrown.
A build with `-D_FORTIFY_SOURCE=3` or with the hardening of the standard library also checks that each
`std::u8string` is UTF-8. This check needs simdutf from your system. The decoders are fuzzed with libFuzzer.

## Not supported

Shared references (tags 28 and 29) are not read into a value; the read gives an error. A plain C++ value holds no
shared reference. Each design that we tried in an earlier library was much slower, or had memory errors that we could
not repair.

## License

[Apache License 2.0](LICENSE)
