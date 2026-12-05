// Writes each case of direction "read" with QCBOR: "name hex", or "name cannot <reason>". The image has no JSON
// library for C, so this file reads the JSON of cases.json itself.
#include <qcbor/qcbor_encode.h>

#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    hex_digits_of_a_byte = 2,
    bits_of_a_hex_digit = 4,
    hex_digits_of_a_code_unit = 4,
    not_a_hex_digit = -1,
    end_of_input = -1,
    first_printable_character = 0x20,
    most_nested_values = 64,
    most_bytes_of_an_item = 65536,
    decimal = 10,
    most_bytes_of_a_code_point = 4,
    bytes_of_a_half_float_item = 3,
    greatest_simple_value = 255
};

enum {
    first_high_surrogate = 0xd800,
    first_low_surrogate = 0xdc00,
    last_low_surrogate = 0xdfff,
    bits_of_a_surrogate = 10,
    first_code_point_of_a_pair = 0x10000,
    first_code_point_of_two_bytes = 0x80,
    first_code_point_of_three_bytes = 0x800,
    lead_of_two_bytes = 0xc0,
    lead_of_three_bytes = 0xe0,
    lead_of_four_bytes = 0xf0,
    lead_of_a_continuation = 0x80,
    bits_of_a_continuation = 6,
    mask_of_a_continuation = 0x3f
};

enum {
    sign_bit_of_a_half = 0x8000,
    exponent_shift_of_a_half = 10,
    exponent_mask_of_a_half = 0x1f,
    fraction_mask_of_a_half = 0x3ff,
    hidden_bit_of_a_half = 0x400,
    exponent_of_a_subnormal_half = -24,
    exponent_bias_of_a_half = 25
};

struct text {
    const char *bytes;
    size_t length;
};

enum json_kind { json_null, json_false, json_true, json_number, json_string, json_array, json_object };

struct json {
    enum json_kind kind;
    struct text text;
    struct text key;
    struct json *first;
    struct json *next;
};

struct reader {
    const char *bytes;
    size_t length;
    size_t at;
    int depth;
};

static struct json *value_of(struct reader *reader);
static const char *add_value(QCBOREncodeContext *encoder, const struct json *value);

static _Noreturn void end_with(const char *message)
{
    fprintf(stderr, "encode: %s\n", message);
    exit(EXIT_FAILURE);
}

static void *allocated(size_t size)
{
    void *memory = calloc(1, size);
    if (memory == NULL)
        end_with("no memory");
    return memory;
}

static int next_character(const struct reader *reader)
{
    return reader->at < reader->length ? (unsigned char)reader->bytes[reader->at] : end_of_input;
}

static void skip_white_space(struct reader *reader)
{
    for (int c = next_character(reader); c == ' ' || c == '\n' || c == '\r' || c == '\t'; c = next_character(reader))
        reader->at++;
}

static void expect(struct reader *reader, const char *word)
{
    for (; *word != '\0'; word++) {
        if (next_character(reader) != (unsigned char)*word)
            end_with("the JSON has another character than expected");
        reader->at++;
    }
}

static int value_of_hex_digit(int digit)
{
    if (digit >= '0' && digit <= '9')
        return digit - '0';
    if (digit >= 'a' && digit <= 'f')
        return digit - 'a' + 0xa;
    if (digit >= 'A' && digit <= 'F')
        return digit - 'A' + 0xa;
    return not_a_hex_digit;
}

static unsigned code_unit_of(struct reader *reader)
{
    unsigned unit = 0;
    for (int digit = 0; digit < hex_digits_of_a_code_unit; digit++) {
        const int value = value_of_hex_digit(next_character(reader));
        if (value == not_a_hex_digit)
            end_with("a \\u escape of the JSON has no four hex digits");
        unit = unit << bits_of_a_hex_digit | (unsigned)value;
        reader->at++;
    }
    return unit;
}

static unsigned code_point_of(struct reader *reader)
{
    const unsigned unit = code_unit_of(reader);
    if (unit < first_high_surrogate || unit > last_low_surrogate)
        return unit;
    if (unit >= first_low_surrogate)
        end_with("a \\u escape of the JSON is a low surrogate with no high surrogate");
    expect(reader, "\\u");
    const unsigned low = code_unit_of(reader);
    if (low < first_low_surrogate || low > last_low_surrogate)
        end_with("a \\u escape of the JSON is a high surrogate with no low surrogate");
    return first_code_point_of_a_pair + ((unit - first_high_surrogate) << bits_of_a_surrogate) + (low - first_low_surrogate);
}

static size_t write_utf8(char *bytes, unsigned code_point)
{
    const unsigned continuations = code_point < first_code_point_of_two_bytes     ? 0
                                   : code_point < first_code_point_of_three_bytes ? 1
                                   : code_point < first_code_point_of_a_pair      ? 2
                                                                                  : 3;
    const unsigned leads[most_bytes_of_a_code_point] = {0, lead_of_two_bytes, lead_of_three_bytes, lead_of_four_bytes};
    bytes[0] = (char)(leads[continuations] | code_point >> (continuations * bits_of_a_continuation));
    for (unsigned at = 1; at <= continuations; at++)
        bytes[at] = (char)(lead_of_a_continuation |
                           (code_point >> ((continuations - at) * bits_of_a_continuation) & mask_of_a_continuation));
    return continuations + 1;
}

static struct text string_of(struct reader *reader)
{
    expect(reader, "\"");
    char *bytes = allocated(reader->length - reader->at + 1);
    size_t length = 0;
    for (;;) {
        const int c = next_character(reader);
        if (c == end_of_input || c < first_printable_character)
            end_with("a string of the JSON does not end");
        reader->at++;
        if (c == '"')
            break;
        if (c != '\\') {
            bytes[length++] = (char)c;
            continue;
        }
        const int escaped = next_character(reader);
        if (escaped == end_of_input)
            end_with("a string of the JSON does not end");
        reader->at++;
        switch (escaped) {
        case '"':
        case '\\':
        case '/':
            bytes[length++] = (char)escaped;
            break;
        case 'b':
            bytes[length++] = '\b';
            break;
        case 'f':
            bytes[length++] = '\f';
            break;
        case 'n':
            bytes[length++] = '\n';
            break;
        case 'r':
            bytes[length++] = '\r';
            break;
        case 't':
            bytes[length++] = '\t';
            break;
        case 'u':
            length += write_utf8(bytes + length, code_point_of(reader));
            break;
        default:
            end_with("a string of the JSON has an unknown escape");
        }
    }
    return (struct text){bytes, length};
}

static struct text number_of(struct reader *reader)
{
    const size_t start = reader->at;
    for (int c = next_character(reader); c > 0 && strchr("-+.eE0123456789", c) != NULL; c = next_character(reader))
        reader->at++;
    const size_t length = reader->at - start;
    if (length == 0)
        end_with("the JSON has a character that starts no value");
    char *bytes = allocated(length + 1);
    memcpy(bytes, reader->bytes + start, length);
    return (struct text){bytes, length};
}

static void read_members(struct reader *reader, struct json *parent, bool with_keys)
{
    const char *end = with_keys ? "}" : "]";
    struct json **link = &parent->first;
    reader->at++;
    skip_white_space(reader);
    if (next_character(reader) == (unsigned char)*end) {
        reader->at++;
        return;
    }
    for (;;) {
        struct text key = {NULL, 0};
        if (with_keys) {
            skip_white_space(reader);
            key = string_of(reader);
            skip_white_space(reader);
            expect(reader, ":");
        }
        struct json *member = value_of(reader);
        member->key = key;
        *link = member;
        link = &member->next;
        skip_white_space(reader);
        if (next_character(reader) != ',')
            break;
        reader->at++;
    }
    expect(reader, end);
}

static struct json *value_of(struct reader *reader)
{
    struct json *value = allocated(sizeof *value);
    if (++reader->depth > most_nested_values)
        end_with("the JSON nests too deep");
    skip_white_space(reader);
    switch (next_character(reader)) {
    case '{':
        value->kind = json_object;
        read_members(reader, value, true);
        break;
    case '[':
        value->kind = json_array;
        read_members(reader, value, false);
        break;
    case '"':
        value->kind = json_string;
        value->text = string_of(reader);
        break;
    case 't':
        value->kind = json_true;
        expect(reader, "true");
        break;
    case 'f':
        value->kind = json_false;
        expect(reader, "false");
        break;
    case 'n':
        value->kind = json_null;
        expect(reader, "null");
        break;
    default:
        value->kind = json_number;
        value->text = number_of(reader);
    }
    reader->depth--;
    return value;
}

static bool text_is(struct text text, const char *word)
{
    return text.length == strlen(word) && memcmp(text.bytes, word, text.length) == 0;
}

static const struct json *member_of(const struct json *object, const char *key)
{
    if (object->kind != json_object)
        end_with("cases.json has another form than expected: no object");
    for (const struct json *member = object->first; member != NULL; member = member->next)
        if (text_is(member->key, key))
            return member;
    return NULL;
}

static const struct json *needed_member_of(const struct json *object, const char *key, enum json_kind kind)
{
    const struct json *member = member_of(object, key);
    if (member == NULL || member->kind != kind)
        end_with("cases.json has another form than expected: a member is missing or of another kind");
    return member;
}

static struct text bytes_of_hex(struct text hex)
{
    if (hex.length % hex_digits_of_a_byte != 0)
        end_with("a hex text of cases.json has an odd length");
    uint8_t *bytes = allocated(hex.length / hex_digits_of_a_byte + 1);
    for (size_t at = 0; at < hex.length; at += hex_digits_of_a_byte) {
        const int high = value_of_hex_digit((unsigned char)hex.bytes[at]);
        const int low = value_of_hex_digit((unsigned char)hex.bytes[at + 1]);
        if (high == not_a_hex_digit || low == not_a_hex_digit)
            end_with("a hex text of cases.json has a character that is no hex digit");
        bytes[at / hex_digits_of_a_byte] = (uint8_t)(high << bits_of_a_hex_digit | low);
    }
    return (struct text){(const char *)bytes, hex.length / hex_digits_of_a_byte};
}

static uint64_t bits_of_hex(struct text hex, size_t size)
{
    const struct text bytes = bytes_of_hex(hex);
    if (bytes.length != size)
        end_with("a float of cases.json has another width than its name says");
    uint64_t bits = 0;
    for (size_t at = 0; at < size; at++)
        bits = bits << CHAR_BIT | (uint8_t)bytes.bytes[at];
    return bits;
}

static uint64_t unsigned_of(struct text digits, bool *fits)
{
    char *end = NULL;
    errno = 0;
    const uint64_t number = strtoull(digits.bytes, &end, decimal);
    if (digits.length == 0 || digits.bytes[0] < '0' || digits.bytes[0] > '9' || end != digits.bytes + digits.length)
        end_with("a number of cases.json is no decimal number");
    *fits = errno != ERANGE;
    return number;
}

static double double_of_half(unsigned bits)
{
    const unsigned exponent = bits >> exponent_shift_of_a_half & exponent_mask_of_a_half;
    const unsigned fraction = bits & fraction_mask_of_a_half;
    double magnitude;
    if (exponent == 0)
        magnitude = ldexp(fraction, exponent_of_a_subnormal_half);
    else if (exponent == exponent_mask_of_a_half)
        magnitude = fraction == 0 ? (double)INFINITY : (double)NAN;
    else
        magnitude = ldexp(fraction + hidden_bit_of_a_half, (int)exponent - exponent_bias_of_a_half);
    return (bits & sign_bit_of_a_half) != 0 ? -magnitude : magnitude;
}

static const char *add_int(QCBOREncodeContext *encoder, struct text number)
{
    const bool is_negative = number.length > 0 && number.bytes[0] == '-';
    bool fits;
    const uint64_t magnitude = unsigned_of((struct text){number.bytes + is_negative, number.length - is_negative}, &fits);
    const uint64_t magnitude_of_the_least = (uint64_t)INT64_MAX + 1;
    if (!fits)
        return "QCBOREncode_AddUInt64 takes a uint64_t, and the integer is outside it";
    if (!is_negative && magnitude > INT64_MAX)
        QCBOREncode_AddUInt64(encoder, magnitude);
    else if (!is_negative)
        QCBOREncode_AddInt64(encoder, (int64_t)magnitude);
    else if (magnitude == magnitude_of_the_least)
        QCBOREncode_AddInt64(encoder, INT64_MIN);
    else if (magnitude < magnitude_of_the_least)
        QCBOREncode_AddInt64(encoder, -(int64_t)magnitude);
    else
        return "QCBOREncode_AddInt64 takes an int64_t, and QCBOR 1.7.0 has no function for a negative integer below INT64_MIN";
    return NULL;
}

static const char *add_half(QCBOREncodeContext *encoder, struct text hex)
{
    const size_t start = QCBOREncode_Tell(encoder);
    QCBOREncode_AddDouble(encoder, double_of_half((unsigned)bits_of_hex(hex, sizeof(uint16_t))));
    if (QCBOREncode_Tell(encoder) - start != bytes_of_a_half_float_item)
        return "QCBOREncode_AddDouble did not write this value as a half float";
    return NULL;
}

static const char *add_members(QCBOREncodeContext *encoder, const struct json *members, bool are_pairs)
{
    if (members->kind != json_array)
        end_with("an array or a map of cases.json is no JSON array");
    for (const struct json *member = members->first; member != NULL; member = member->next) {
        const char *reason;
        if (!are_pairs) {
            reason = add_value(encoder, member);
        } else {
            if (member->kind != json_array || member->first == NULL || member->first->next == NULL ||
                member->first->next->next != NULL)
                end_with("a pair of a map of cases.json has not two members");
            reason = add_value(encoder, member->first);
            if (reason == NULL)
                reason = add_value(encoder, member->first->next);
        }
        if (reason != NULL)
            return reason;
    }
    return NULL;
}

static const char *add_object(QCBOREncodeContext *encoder, const struct json *value)
{
    const struct json *content = value->first;
    while (content != NULL && text_is(content->key, "value"))
        content = content->next;
    if (content == NULL)
        end_with("a value of cases.json names no kind");
    const struct text kind = content->key;
    const struct text text = content->text;
    const char *reason = NULL;
    bool fits;
    if (text_is(kind, "undefined")) {
        QCBOREncode_AddUndef(encoder);
    } else if (text_is(kind, "array")) {
        QCBOREncode_OpenArray(encoder);
        reason = add_members(encoder, content, false);
        QCBOREncode_CloseArray(encoder);
    } else if (text_is(kind, "map")) {
        QCBOREncode_OpenMap(encoder);
        reason = add_members(encoder, content, true);
        QCBOREncode_CloseMap(encoder);
    } else if (text_is(kind, "simple")) {
        if (content->kind != json_number)
            end_with("a simple value of cases.json is no number");
        const uint64_t number = unsigned_of(text, &fits);
        if (!fits || number > greatest_simple_value)
            end_with("a simple value of cases.json is above 255");
        QCBOREncode_AddSimple(encoder, (uint8_t)number);
    } else if (content->kind != json_string) {
        end_with("a value of cases.json has a content of another kind than expected");
    } else if (text_is(kind, "int")) {
        reason = add_int(encoder, text);
    } else if (text_is(kind, "float16")) {
        reason = add_half(encoder, text);
    } else if (text_is(kind, "float32")) {
        const uint32_t bits = (uint32_t)bits_of_hex(text, sizeof bits);
        float number;
        memcpy(&number, &bits, sizeof number);
        QCBOREncode_AddFloatNoPreferred(encoder, number);
    } else if (text_is(kind, "float64")) {
        const uint64_t bits = bits_of_hex(text, sizeof bits);
        double number;
        memcpy(&number, &bits, sizeof number);
        QCBOREncode_AddDoubleNoPreferred(encoder, number);
    } else if (text_is(kind, "bstr")) {
        const struct text bytes = bytes_of_hex(text);
        QCBOREncode_AddBytes(encoder, (UsefulBufC){bytes.bytes, bytes.length});
    } else if (text_is(kind, "tstr")) {
        QCBOREncode_AddText(encoder, (UsefulBufC){text.bytes, text.length});
    } else if (text_is(kind, "tag")) {
        const struct json *tagged = member_of(value, "value");
        const uint64_t number = unsigned_of(text, &fits);
        if (tagged == NULL || !fits)
            end_with("a tag of cases.json has no value or a number above 64 bits");
        QCBOREncode_AddTag(encoder, number);
        reason = add_value(encoder, tagged);
    } else {
        reason = "the driver has no form for this kind";
    }
    return reason;
}

static const char *add_value(QCBOREncodeContext *encoder, const struct json *value)
{
    switch (value->kind) {
    case json_true:
    case json_false:
        QCBOREncode_AddBool(encoder, value->kind == json_true);
        return NULL;
    case json_null:
        QCBOREncode_AddNULL(encoder);
        return NULL;
    case json_object:
        return add_object(encoder, value);
    default:
        end_with("a value of cases.json is no true, false, null or object");
    }
}

static struct text content_of_file(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL)
        end_with("cannot open cases.json");
    size_t capacity = most_bytes_of_an_item;
    size_t length = 0;
    char *bytes = allocated(capacity);
    for (;;) {
        length += fread(bytes + length, 1, capacity - length, file);
        if (length < capacity)
            break;
        capacity *= 2;
        bytes = realloc(bytes, capacity);
        if (bytes == NULL)
            end_with("no memory");
    }
    if (ferror(file) != 0)
        end_with("cannot read cases.json");
    fclose(file);
    return (struct text){bytes, length};
}

int main(int argc, char **argv)
{
    static uint8_t storage[most_bytes_of_an_item];
    if (argc != 2)
        end_with("usage: encode <cases.json>");
    const struct text file = content_of_file(argv[1]);
    struct reader reader = {file.bytes, file.length, 0, 0};
    const struct json *root = value_of(&reader);
    const struct json *cases = needed_member_of(root, "cases", json_array);
    for (const struct json *a_case = cases->first; a_case != NULL; a_case = a_case->next) {
        if (!text_is(needed_member_of(a_case, "direction", json_string)->text, "read"))
            continue;
        const struct text name = needed_member_of(a_case, "name", json_string)->text;
        const struct json *value = member_of(a_case, "value");
        if (value == NULL)
            end_with("a case of cases.json has no value");
        QCBOREncodeContext encoder;
        UsefulBufC item;
        QCBOREncode_Init(&encoder, (UsefulBuf){storage, sizeof storage});
        const char *reason = add_value(&encoder, value);
        const QCBORError error = QCBOREncode_Finish(&encoder, &item);
        if (reason != NULL) {
            printf("%s cannot %s\n", name.bytes, reason);
        } else if (error != QCBOR_SUCCESS) {
            printf("%s cannot QCBOREncode_Finish gives %s\n", name.bytes, qcbor_err_to_str(error));
        } else {
            printf("%s ", name.bytes);
            for (size_t at = 0; at < item.len; at++)
                printf("%02x", ((const uint8_t *)item.ptr)[at]);
            printf("\n");
        }
    }
    return EXIT_SUCCESS;
}
