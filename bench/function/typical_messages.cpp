// The bench of plain CBOR for a COSE_Sign1 of RFC 9052, section 4.2: an array of the protected header as a byte
// string, the unprotected header as a map from an integer label to a byte string (a key identifier of 8 bytes
// under the label 4), the payload as a byte string, and a signature of 64 bytes. The payload has 100 or 1024 bytes.
// cose_sign1_as_a_tuple: the message with its tag 18, written and read as one cbor::tagged_item of a std::tuple.
// Built with -DSIGNATURE_OF_FIXED_SIZE, its signature is a std::array<std::byte, 64>: a byte string of fixed size,
// which the decode copies into the array and which a read of another length refuses.
// cose_sign1_item_by_item: the message without its tag; the row that encodes puts the head of the array as one
// byte and then each of the four items, and the row that decodes reads each of the four items through a path.
// Every row that decodes fills views into the message and copies no bytes, but the signature of fixed size. Each row handles as many messages
// as fill COLD_BYTES; a row that decodes reads each from a block of its own, a row that encodes writes into one
// std::vector that keeps its memory.
// schema_signature: a key identifier and a signature of 64 bytes as one struct of cbor::schema, written with
// encode and read with decode and with unverified_decode. The signature is a std::array<std::byte, 64> that the
// read copies; its bytes count up, and the last read is compared with the value that was written.
#include "memory_probe.hpp"

#include <benchmark/benchmark.h>
#include <cbor/path.hpp>
#include <cbor/schema.hpp>
#include <cbor/structs.hpp>

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

namespace typical_messages
{

using bytes = std::span<const std::byte>;
constexpr std::size_t size_of_a_signature = 64;

struct cose_sign1 {
    bytes protected_header;
    std::map<std::int64_t, bytes> unprotected_header;
    bytes payload;
    bytes signature;
};
#ifdef SIGNATURE_OF_FIXED_SIZE
using signature = std::array<std::byte, size_of_a_signature>;
#else
using signature = bytes;
#endif
using cose_sign1_as_a_tuple = cbor::tagged_item<std::tuple<bytes, std::map<std::int64_t, bytes>, bytes, signature>, 18>;

struct schema_signature {
    std::uint32_t key_identifier;
    std::array<std::byte, size_of_a_signature> signature;
    bool operator==(const schema_signature &) const = default;
};

}
CBOR_DEFINE_TYPE(typical_messages::schema_signature, 3610);

namespace
{
using typical_messages::bytes, typical_messages::cose_sign1, typical_messages::cose_sign1_as_a_tuple,
    typical_messages::size_of_a_signature;
constexpr std::size_t size_of_a_key_identifier = 8;
constexpr std::int64_t label_of_the_key_identifier = 4;
constexpr std::byte head_of_an_array_of_four_items{0x84};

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
void put(std::vector<std::byte> &message, const cose_sign1_as_a_tuple &value) { cbor::structs::encode(message, value); }

bool take(const std::vector<std::byte> &message, cose_sign1 &value)
{
    const auto first = cbor::structs::at_path<"$[0]">(message, value.protected_header);
    const auto second = cbor::structs::at_path<"$[1]">(message, value.unprotected_header);
    const auto third = cbor::structs::at_path<"$[2]">(message, value.payload);
    const auto fourth = cbor::structs::at_path<"$[3]">(message, value.signature);
    return first && second && third && fourth;
}
bool take(const std::vector<std::byte> &message, cose_sign1_as_a_tuple &value)
{
    const auto result = cbor::structs::decode(message, value);
    return static_cast<bool>(result);
}

std::size_t size_of_what_was_read(const cose_sign1 &value)
{
    return value.protected_header.size() + value.unprotected_header.size() + value.payload.size() + value.signature.size();
}
std::size_t size_of_what_was_read(const cose_sign1_as_a_tuple &value)
{
    const auto &[protected_header, unprotected_header, payload, signature] = value.content;
    return protected_header.size() + unprotected_header.size() + payload.size() + signature.size();
}

template <class Signature> Signature signature_of(bytes written)
{
    if constexpr (std::same_as<Signature, bytes>) {
        return written;
    } else {
        Signature copied{};
        std::ranges::copy(written, copied.begin());
        return copied;
    }
}

template <class Message> Message the_message(std::size_t size);
template <> cose_sign1 the_message<cose_sign1>(std::size_t size) { return the_cose_sign1(size); }
template <> cose_sign1_as_a_tuple the_message<cose_sign1_as_a_tuple>(std::size_t size)
{
    const cose_sign1 parts = the_cose_sign1(size);
    return {{parts.protected_header, parts.unprotected_header, parts.payload,
             signature_of<typical_messages::signature>(parts.signature)}};
}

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

typical_messages::schema_signature the_schema_signature()
{
    typical_messages::schema_signature made{7, {}};
    std::ranges::generate(made.signature, [next = std::uint8_t{0}]() mutable { return std::byte{++next}; });
    return made;
}

void schema_signature_encode(benchmark::State &state)
{
    const typical_messages::schema_signature value = the_schema_signature();
    std::vector<std::byte> message;
    cbor::schema::encode(message, value);
    const std::size_t count = count_of_messages_in_the_cold_bytes(message.size());
    for (auto _ : state) {
        for (std::size_t i = 0; i < count; ++i) {
            message.clear();
            cbor::schema::encode(message, value);
            benchmark::DoNotOptimize(message);
        }
    }
    state.counters["bytes_of_the_message"] = static_cast<double>(message.size());
}

template <bool IsChecked> void schema_signature_read(benchmark::State &state)
{
    const typical_messages::schema_signature value = the_schema_signature();
    std::vector<std::byte> message;
    cbor::schema::encode(message, value);
    const std::vector<std::vector<std::byte>> all(count_of_messages_in_the_cold_bytes(message.size()), message);
    typical_messages::schema_signature read{};
    for (auto _ : state) {
        for (const std::vector<std::byte> &copy : all) {
            const cbor::decode_result result =
                IsChecked ? cbor::schema::decode(copy, read) : cbor::schema::unverified_decode(copy, read);
            if (!result) [[unlikely]]
                throw std::logic_error("bench: a message was refused");
            benchmark::DoNotOptimize(read);
        }
    }
    if (read != value)
        throw std::logic_error("bench: the values are not the ones that were written");
    state.counters["bytes_of_the_message"] = static_cast<double>(message.size());
}

BENCHMARK(schema_signature_encode);
BENCHMARK(schema_signature_read<true>)->Name("schema_signature_decode");
BENCHMARK(schema_signature_read<false>)->Name("schema_signature_unverified_decode");
BENCHMARK(encode<cose_sign1_as_a_tuple>)->Name("cose_sign1_as_a_tuple_encode")->Arg(100)->Arg(1024);
BENCHMARK(decode<cose_sign1_as_a_tuple>)->Name("cose_sign1_as_a_tuple_decode")->Arg(100)->Arg(1024);
BENCHMARK(encode<cose_sign1>)->Name("cose_sign1_item_by_item_encode")->Arg(100)->Arg(1024);
BENCHMARK(decode<cose_sign1>)->Name("cose_sign1_item_by_item_decode")->Arg(100)->Arg(1024);

}

namespace
{
BENCHMARK(memory_probe)->Name("memory_probe_after");
}

BENCHMARK_MAIN();
