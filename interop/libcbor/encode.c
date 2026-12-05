// Writes each case of direction "read" with libcbor in its default configuration: "name hex", or
// "name cannot <reason>". The image has no JSON library for C, so this file reads the JSON of cases.json itself.
#include <cbor.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    hex_digits_of_a_byte = 2,
    bits_of_a_hex_digit = 4,
    hex_digits_of_a_code_unit = 4,
    first_printable_character = 0x20,
    not_a_hex_digit = -1,
    most_nested_values = 64,
    most_characters_of_a_number = 31,
    decimal = 10,
    members_of_a_pair = 2
};

struct text {
    const char *bytes;
    size_t length;
};

enum json_kind { json_null, json_false, json_true, json_number, json_string, json_array, json_object };

struct json {
    enum json_kind kind;
    double number;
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

static cbor_item_t *made(cbor_item_t *item)
{
    if (item == NULL)
        end_with("libcbor made no item");
    return item;
}

static char byte_at(const struct reader *reader, size_t at)
{
    return at < reader->length ? reader->bytes[at] : '\0';
}

static int value_of_hex_digit(char digit)
{
    if (digit >= '0' && digit <= '9')
        return digit - '0';
    if (digit >= 'a' && digit <= 'f')
        return digit - 'a' + 10;
    if (digit >= 'A' && digit <= 'F')
        return digit - 'A' + 10;
    return not_a_hex_digit;
}

static void skip_space(struct reader *reader)
{
    while (byte_at(reader, reader->at) != '\0' && strchr(" \t\r\n", byte_at(reader, reader->at)) != NULL)
        ++reader->at;
}

static void expect(struct reader *reader, const char *word)
{
    for (; *word != '\0'; ++word, ++reader->at)
        if (byte_at(reader, reader->at) != *word)
            end_with("cases.json is not JSON");
}

static uint32_t read_code_unit(struct reader *reader)
{
    uint32_t unit = 0;
    for (int digit = 0; digit < hex_digits_of_a_code_unit; ++digit, ++reader->at) {
        const int value = value_of_hex_digit(byte_at(reader, reader->at));
        if (value == not_a_hex_digit)
            end_with("a \\u escape of cases.json has no four hex digits");
        unit = unit << bits_of_a_hex_digit | (uint32_t)value;
    }
    return unit;
}

static uint32_t read_escaped_code_point(struct reader *reader)
{
    const uint32_t unit = read_code_unit(reader);
    if (unit < 0xd800 || unit > 0xdfff)
        return unit;
    if (unit > 0xdbff || byte_at(reader, reader->at) != '\\' || byte_at(reader, reader->at + 1) != 'u')
        end_with("a \\u escape of cases.json is half of a surrogate pair");
    reader->at += 2;
    const uint32_t low = read_code_unit(reader);
    if (low < 0xdc00 || low > 0xdfff)
        end_with("a \\u escape of cases.json is half of a surrogate pair");
    return 0x10000 + ((unit - 0xd800) << 10 | (low - 0xdc00));
}

static size_t write_utf8(char *to, uint32_t code_point)
{
    if (code_point < 0x80) {
        to[0] = (char)code_point;
        return 1;
    }
    if (code_point < 0x800) {
        to[0] = (char)(0xc0 | code_point >> 6);
        to[1] = (char)(0x80 | (code_point & 0x3f));
        return 2;
    }
    if (code_point < 0x10000) {
        to[0] = (char)(0xe0 | code_point >> 12);
        to[1] = (char)(0x80 | (code_point >> 6 & 0x3f));
        to[2] = (char)(0x80 | (code_point & 0x3f));
        return 3;
    }
    to[0] = (char)(0xf0 | code_point >> 18);
    to[1] = (char)(0x80 | (code_point >> 12 & 0x3f));
    to[2] = (char)(0x80 | (code_point >> 6 & 0x3f));
    to[3] = (char)(0x80 | (code_point & 0x3f));
    return 4;
}

static struct text read_string(struct reader *reader)
{
    expect(reader, "\"");
    size_t end = reader->at;
    while (byte_at(reader, end) != '"') {
        if ((unsigned char)byte_at(reader, end) < first_printable_character)
            end_with("a string of cases.json does not end");
        end += byte_at(reader, end) == '\\' ? 2 : 1;
    }
    char *bytes = allocated(end - reader->at + 1);
    size_t length = 0;
    while (byte_at(reader, reader->at) != '"') {
        const char byte = byte_at(reader, reader->at++);
        if (byte != '\\') {
            bytes[length++] = byte;
            continue;
        }
        const char escaped = byte_at(reader, reader->at++);
        const char *names = "\"\\/bfnrt";
        const char *means = "\"\\/\b\f\n\r\t";
        const char *found = escaped == '\0' ? NULL : strchr(names, escaped);
        if (found != NULL)
            bytes[length++] = means[found - names];
        else if (escaped == 'u')
            length += write_utf8(&bytes[length], read_escaped_code_point(reader));
        else
            end_with("a string of cases.json holds an escape that JSON does not have");
    }
    ++reader->at;
    return (struct text){bytes, length};
}

static double read_number(struct reader *reader)
{
    char characters[most_characters_of_a_number + 1] = {0};
    size_t count = 0;
    while (byte_at(reader, reader->at) != '\0' && strchr("+-0123456789.eE", byte_at(reader, reader->at)) != NULL) {
        if (count == most_characters_of_a_number)
            end_with("a number of cases.json is too long");
        characters[count++] = byte_at(reader, reader->at++);
    }
    char *end = characters;
    const double number = strtod(characters, &end);
    if (count == 0 || end != &characters[count])
        end_with("cases.json is not JSON");
    return number;
}

static struct json *read_value(struct reader *reader)
{
    if (++reader->depth > most_nested_values)
        end_with("cases.json nests too deep");
    struct json *value = allocated(sizeof *value);
    struct json **last = &value->first;
    skip_space(reader);
    const char first = byte_at(reader, reader->at);
    if (first == '{' || first == '[') {
        const char *close = first == '{' ? "}" : "]";
        value->kind = first == '{' ? json_object : json_array;
        ++reader->at;
        skip_space(reader);
        while (byte_at(reader, reader->at) != close[0]) {
            if (value->first != NULL)
                expect(reader, ",");
            struct text key = {NULL, 0};
            if (first == '{') {
                skip_space(reader);
                key = read_string(reader);
                skip_space(reader);
                expect(reader, ":");
            }
            *last = read_value(reader);
            (*last)->key = key;
            last = &(*last)->next;
            skip_space(reader);
        }
        ++reader->at;
    } else if (first == '"') {
        value->kind = json_string;
        value->text = read_string(reader);
    } else if (first == 't') {
        value->kind = json_true;
        expect(reader, "true");
    } else if (first == 'f') {
        value->kind = json_false;
        expect(reader, "false");
    } else if (first == 'n') {
        value->kind = json_null;
        expect(reader, "null");
    } else {
        value->kind = json_number;
        value->number = read_number(reader);
    }
    --reader->depth;
    return value;
}

static int is_the_text(struct text text, const char *word)
{
    return text.length == strlen(word) && memcmp(text.bytes, word, text.length) == 0;
}

static const struct json *member_of(const struct json *object, const char *key)
{
    if (object->kind != json_object)
        end_with("cases.json holds another value where the form has an object");
    for (const struct json *member = object->first; member != NULL; member = member->next)
        if (is_the_text(member->key, key))
            return member;
    return NULL;
}

static struct text text_of(const struct json *value)
{
    if (value == NULL || value->kind != json_string)
        end_with("cases.json holds another value where the form has a string");
    return value->text;
}

static size_t count_of(const struct json *array)
{
    if (array == NULL || array->kind != json_array)
        end_with("cases.json holds another value where the form has an array");
    size_t count = 0;
    for (const struct json *member = array->first; member != NULL; member = member->next)
        ++count;
    return count;
}

static int the_decimal_text_fits_64_bits(struct text digits, uint64_t *value)
{
    if (digits.length == 0 || digits.bytes[0] < '0' || digits.bytes[0] > '9')
        end_with("an int or a tag of cases.json is not decimal text");
    char *end = NULL;
    errno = 0;
    *value = strtoull(digits.bytes, &end, decimal);
    if (end != digits.bytes + digits.length)
        end_with("an int or a tag of cases.json is not decimal text");
    return errno != ERANGE;
}

static cbor_item_t *integer_of(struct text digits, const char **cannot)
{
    uint64_t value = 0;
    if (digits.length == 0 || digits.bytes[0] != '-') {
        if (!the_decimal_text_fits_64_bits(digits, &value)) {
            *cannot = "an unsigned integer of CBOR has 64 bits";
            return NULL;
        }
        if (value <= UINT8_MAX)
            return made(cbor_build_uint8((uint8_t)value));
        if (value <= UINT16_MAX)
            return made(cbor_build_uint16((uint16_t)value));
        if (value <= UINT32_MAX)
            return made(cbor_build_uint32((uint32_t)value));
        return made(cbor_build_uint64(value));
    }
    const struct text magnitude = {digits.bytes + 1, digits.length - 1};
    if (!the_decimal_text_fits_64_bits(magnitude, &value)) {
        if (is_the_text(magnitude, "18446744073709551616"))
            return made(cbor_build_negint64(UINT64_MAX));
        *cannot = "the argument of a negative integer of CBOR has 64 bits";
        return NULL;
    }
    if (value == 0)
        end_with("an int of cases.json is -0");
    const uint64_t argument = value - 1;
    if (argument <= UINT8_MAX)
        return made(cbor_build_negint8((uint8_t)argument));
    if (argument <= UINT16_MAX)
        return made(cbor_build_negint16((uint16_t)argument));
    if (argument <= UINT32_MAX)
        return made(cbor_build_negint32((uint32_t)argument));
    return made(cbor_build_negint64(argument));
}

static uint64_t bits_of(struct text hex, size_t size)
{
    if (hex.length != hex_digits_of_a_byte * size)
        end_with("a float of cases.json has another width than its name");
    uint64_t bits = 0;
    for (size_t at = 0; at < hex.length; ++at) {
        const int value = value_of_hex_digit(hex.bytes[at]);
        if (value == not_a_hex_digit)
            end_with("a float of cases.json is not hex");
        bits = bits << bits_of_a_hex_digit | (uint64_t)value;
    }
    return bits;
}

static cbor_item_t *byte_string_of(struct text hex)
{
    if (hex.length % hex_digits_of_a_byte != 0)
        end_with("a bstr of cases.json is not hex");
    const size_t length = hex.length / hex_digits_of_a_byte;
    unsigned char *bytes = allocated(length + 1);
    for (size_t at = 0; at < length; ++at) {
        const int high = value_of_hex_digit(hex.bytes[hex_digits_of_a_byte * at]);
        const int low = value_of_hex_digit(hex.bytes[hex_digits_of_a_byte * at + 1]);
        if (high == not_a_hex_digit || low == not_a_hex_digit)
            end_with("a bstr of cases.json is not hex");
        bytes[at] = (unsigned char)(high << bits_of_a_hex_digit | low);
    }
    cbor_item_t *item = made(cbor_build_bytestring(bytes, length));
    free(bytes);
    return item;
}

static cbor_item_t *item_of(const struct json *value, const char **cannot);

static cbor_item_t *array_of(const struct json *members, const char **cannot)
{
    cbor_item_t *array = made(cbor_new_definite_array(count_of(members)));
    for (const struct json *member = members->first; member != NULL; member = member->next) {
        cbor_item_t *item = item_of(member, cannot);
        if (item == NULL) {
            cbor_decref(&array);
            return NULL;
        }
        if (!cbor_array_push(array, cbor_move(item)))
            end_with("cbor_array_push took no item");
    }
    return array;
}

static cbor_item_t *map_of(const struct json *pairs, const char **cannot)
{
    cbor_item_t *map = made(cbor_new_definite_map(count_of(pairs)));
    for (const struct json *pair = pairs->first; pair != NULL; pair = pair->next) {
        if (count_of(pair) != members_of_a_pair)
            end_with("a pair of a map of cases.json has no two members");
        cbor_item_t *key = item_of(pair->first, cannot);
        cbor_item_t *content = key == NULL ? NULL : item_of(pair->first->next, cannot);
        if (content == NULL) {
            if (key != NULL)
                cbor_decref(&key);
            cbor_decref(&map);
            return NULL;
        }
        if (!cbor_map_add(map, (struct cbor_pair){.key = cbor_move(key), .value = cbor_move(content)}))
            end_with("cbor_map_add took no pair");
    }
    return map;
}

static cbor_item_t *item_of(const struct json *value, const char **cannot)
{
    if (value->kind == json_null)
        return made(cbor_new_null());
    if (value->kind == json_true || value->kind == json_false)
        return made(cbor_build_bool(value->kind == json_true));
    const struct json *content = value->kind == json_object ? value->first : NULL;
    if (content != NULL && is_the_text(content->key, "value"))
        content = content->next;
    if (content == NULL)
        end_with("a value of cases.json has no kind");
    if (is_the_text(content->key, "int"))
        return integer_of(text_of(content), cannot);
    if (is_the_text(content->key, "float16")) {
        const uint16_t bits = (uint16_t)bits_of(text_of(content), sizeof bits);
        _Float16 half;
        memcpy(&half, &bits, sizeof half);
        return made(cbor_build_float2((float)half));
    }
    if (is_the_text(content->key, "float32")) {
        const uint32_t bits = (uint32_t)bits_of(text_of(content), sizeof bits);
        float single;
        memcpy(&single, &bits, sizeof single);
        return made(cbor_build_float4(single));
    }
    if (is_the_text(content->key, "float64")) {
        const uint64_t bits = bits_of(text_of(content), sizeof bits);
        double number;
        memcpy(&number, &bits, sizeof number);
        return made(cbor_build_float8(number));
    }
    if (is_the_text(content->key, "bstr"))
        return byte_string_of(text_of(content));
    if (is_the_text(content->key, "tstr"))
        return made(cbor_build_stringn(text_of(content).bytes, text_of(content).length));
    if (is_the_text(content->key, "array"))
        return array_of(content, cannot);
    if (is_the_text(content->key, "map"))
        return map_of(content, cannot);
    if (is_the_text(content->key, "tag")) {
        uint64_t number = 0;
        if (!the_decimal_text_fits_64_bits(text_of(content), &number)) {
            *cannot = "a tag number of CBOR has 64 bits";
            return NULL;
        }
        const struct json *tagged = member_of(value, "value");
        if (tagged == NULL)
            end_with("a tag of cases.json has no value");
        cbor_item_t *item = item_of(tagged, cannot);
        return item == NULL ? NULL : made(cbor_build_tag(number, cbor_move(item)));
    }
    if (is_the_text(content->key, "undefined"))
        return made(cbor_new_undef());
    if (is_the_text(content->key, "simple")) {
        if (content->kind != json_number || content->number < 0 || content->number > UINT8_MAX ||
            content->number != (uint8_t)content->number) {
            *cannot = "a simple value of CBOR is a number from 0 to 255";
            return NULL;
        }
        return made(cbor_build_ctrl((uint8_t)content->number));
    }
    *cannot = "the driver has no form for this kind";
    return NULL;
}

static struct reader reader_of_file(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL || fseek(file, 0, SEEK_END) != 0)
        end_with("the file of the cases does not open");
    const long size = ftell(file);
    if (size < 0 || fseek(file, 0, SEEK_SET) != 0)
        end_with("the file of the cases has no size");
    char *bytes = allocated((size_t)size + 1);
    const size_t length = fread(bytes, 1, (size_t)size, file);
    fclose(file);
    return (struct reader){bytes, length, 0, 0};
}

int main(int count, char **arguments)
{
    if (count != 2)
        end_with("usage: encode <cases.json>");
    struct reader reader = reader_of_file(arguments[1]);
    const struct json *cases = member_of(read_value(&reader), "cases");
    count_of(cases);
    for (const struct json *one = cases->first; one != NULL; one = one->next) {
        if (!is_the_text(text_of(member_of(one, "direction")), "read"))
            continue;
        const struct text name = text_of(member_of(one, "name"));
        const struct json *value = member_of(one, "value");
        if (value == NULL)
            end_with("a case of cases.json has no value");
        const char *cannot = NULL;
        cbor_item_t *item = item_of(value, &cannot);
        unsigned char *bytes = NULL;
        size_t capacity = 0;
        const size_t length = item == NULL ? 0 : cbor_serialize_alloc(item, &bytes, &capacity);
        printf("%.*s ", (int)name.length, name.bytes);
        if (item == NULL)
            printf("cannot %s", cannot);
        else if (length == 0)
            printf("cannot cbor_serialize_alloc wrote nothing");
        for (size_t at = 0; at < length; ++at)
            printf("%02x", bytes[at]);
        printf("\n");
        free(bytes);
        if (item != NULL)
            cbor_decref(&item);
    }
    return EXIT_SUCCESS;
}
