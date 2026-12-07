// The bench of plain CBOR for two kinds of messages that many programs send.
// cose_sign1: a COSE_Sign1 of RFC 9052 without its tag: an array of the protected header as a byte string, the
// unprotected header as a map from an integer label to a byte string (a key identifier of 8 bytes under the
// label 4), the payload as a byte string, and a signature of 64 bytes. cbor::structs has no type for an array
// of different items, so the row that encodes puts the head of the array as one byte and then each of the four
// items, and the row that decodes reads each of the four items through a path. The payload has 100 or 1024 bytes.
// http_response: a struct with a status, ten header fields as a map from a text to a text, and a body of 100 or
// 1024 bytes as a byte string. http_request: a struct with a method, a target and the same ten header fields.
// cbor::structs writes a struct as a map with the names of its members as keys.
// Every row that decodes fills views into the message and copies no text and no bytes. Each row handles as many
// messages as fill COLD_BYTES; a row that decodes reads each from a block of its own, a row that encodes writes
// into one std::vector that keeps its memory.
#include "memory_probe.hpp"

#include <benchmark/benchmark.h>
#include <cbor/path.hpp>
#include <cbor/structs.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace typical_messages
{

using bytes = std::span<const std::byte>;

struct http_response {
    std::uint16_t status;
    std::map<std::string_view, std::string_view> headers;
    bytes body;
};
struct http_request {
    std::string_view method;
    std::string_view target;
    std::map<std::string_view, std::string_view> headers;
};
struct cose_sign1 {
    bytes protected_header;
    std::map<std::int64_t, bytes> unprotected_header;
    bytes payload;
    bytes signature;
};

}

namespace
{
using typical_messages::bytes, typical_messages::cose_sign1, typical_messages::http_request, typical_messages::http_response;

constexpr std::size_t size_of_a_signature = 64;
constexpr std::size_t size_of_a_key_identifier = 8;
constexpr std::int64_t label_of_the_key_identifier = 4;
constexpr std::byte head_of_an_array_of_four_items{0x84};

const std::map<std::string_view, std::string_view> &the_header_fields()
{
    static const std::map<std::string_view, std::string_view> fields{
        {"accept-ranges", "bytes"},
        {"cache-control", "public, max-age=3600"},
        {"content-encoding", "identity"},
        {"content-length", "1024"},
        {"content-type", "application/cbor"},
        {"date", "Mon, 07 Dec 2026 05:00:00 GMT"},
        {"etag", "\"5f3c2a1b9d7e\""},
        {"server", "example/1.0"},
        {"strict-transport-security", "max-age=31536000"},
        {"vary", "accept-encoding"},
    };
    return fields;
}

const std::vector<std::byte> &bytes_of(std::size_t size)
{
    static const std::vector<std::byte> all(4096, std::byte{0x5a});
    static std::map<std::size_t, std::vector<std::byte>> made;
    return made.try_emplace(size, all.begin(), all.begin() + static_cast<std::ptrdiff_t>(size)).first->second;
}

std::size_t count_of_messages_in_the_cold_bytes(std::size_t size_of_a_message)
{
    char const *const given = std::getenv("COLD_BYTES");
    if (given == nullptr)
        throw std::logic_error("bench: COLD_BYTES is not set");
    return static_cast<std::size_t>(std::stoull(std::string{given})) / size_of_a_message;
}

cose_sign1 the_cose_sign1(std::size_t size_of_the_payload)
{
    static const std::vector<std::byte> protected_header = [] {
        std::vector<std::byte> made;
        cbor::structs::encode(made, std::map<std::int64_t, std::int64_t>{{1, -7}});
        return made;
    }();
    return {protected_header,
            {{label_of_the_key_identifier, bytes_of(size_of_a_key_identifier)}},
            bytes_of(size_of_the_payload),
            bytes_of(size_of_a_signature)};
}

void put(std::vector<std::byte> &message, const cose_sign1 &value)
{
    message.push_back(head_of_an_array_of_four_items);
    cbor::structs::encode(message, value.protected_header);
    cbor::structs::encode(message, value.unprotected_header);
    cbor::structs::encode(message, value.payload);
    cbor::structs::encode(message, value.signature);
}
void put(std::vector<std::byte> &message, const http_response &value) { cbor::structs::encode(message, value); }
void put(std::vector<std::byte> &message, const http_request &value) { cbor::structs::encode(message, value); }

bool take(const std::vector<std::byte> &message, cose_sign1 &value)
{
    const auto first = cbor::at_path<"$[0]">(message, value.protected_header);
    const auto second = cbor::at_path<"$[1]">(message, value.unprotected_header);
    const auto third = cbor::at_path<"$[2]">(message, value.payload);
    const auto fourth = cbor::at_path<"$[3]">(message, value.signature);
    return first && second && third && fourth;
}
bool take(const std::vector<std::byte> &message, http_response &value)
{
    const auto result = cbor::structs::decode(message, value);
    return static_cast<bool>(result);
}
bool take(const std::vector<std::byte> &message, http_request &value)
{
    const auto result = cbor::structs::decode(message, value);
    return static_cast<bool>(result);
}

std::size_t size_of_what_was_read(const cose_sign1 &value)
{
    return value.protected_header.size() + value.unprotected_header.size() + value.payload.size() + value.signature.size();
}
std::size_t size_of_what_was_read(const http_response &value) { return value.headers.size() + value.body.size() + value.status; }
std::size_t size_of_what_was_read(const http_request &value) { return value.headers.size() + value.method.size() + value.target.size(); }

template <class Message> Message the_message(std::size_t size);
template <> cose_sign1 the_message<cose_sign1>(std::size_t size) { return the_cose_sign1(size); }
template <> http_response the_message<http_response>(std::size_t size) { return {200, the_header_fields(), bytes_of(size)}; }
template <> http_request the_message<http_request>(std::size_t) { return {"GET", "/api/v1/items?limit=50&offset=100", the_header_fields()}; }

template <class Message> void encode(benchmark::State &state)
{
    const Message value = the_message<Message>(static_cast<std::size_t>(state.range(0)));
    std::vector<std::byte> message;
    put(message, value);
    const std::size_t count = count_of_messages_in_the_cold_bytes(message.size());
    for (auto _ : state) {
        for (std::size_t i = 0; i < count; ++i) {
            message.clear();
            put(message, value);
            benchmark::DoNotOptimize(message);
        }
    }
    state.counters["bytes_of_the_message"] = static_cast<double>(message.size());
}

template <class Message> void decode(benchmark::State &state)
{
    const Message value = the_message<Message>(static_cast<std::size_t>(state.range(0)));
    std::vector<std::byte> message;
    put(message, value);
    const std::vector<std::vector<std::byte>> all(count_of_messages_in_the_cold_bytes(message.size()), message);
    Message read{};
    for (auto _ : state) {
        for (const std::vector<std::byte> &copy : all) {
            if (!take(copy, read)) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            benchmark::DoNotOptimize(read);
        }
    }
    if (size_of_what_was_read(read) != size_of_what_was_read(value))
        throw std::logic_error("bench: the values are not the ones that were written");
    state.counters["bytes_of_the_message"] = static_cast<double>(message.size());
}

BENCHMARK(encode<cose_sign1>)->Name("cose_sign1_encode")->Arg(100)->Arg(1024);
BENCHMARK(decode<cose_sign1>)->Name("cose_sign1_decode")->Arg(100)->Arg(1024);
BENCHMARK(encode<http_response>)->Name("http_response_encode")->Arg(100)->Arg(1024);
BENCHMARK(decode<http_response>)->Name("http_response_decode")->Arg(100)->Arg(1024);
BENCHMARK(encode<http_request>)->Name("http_request_encode")->Arg(0);
BENCHMARK(decode<http_request>)->Name("http_request_decode")->Arg(0);

}

namespace
{
BENCHMARK(memory_probe)->Name("memory_probe_after");
}

BENCHMARK_MAIN();
