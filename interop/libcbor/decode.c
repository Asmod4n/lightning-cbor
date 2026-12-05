// Reads lines "name hex" and prints "name <the value that libcbor decoded, in the neutral form>" or
// "name error <text>".
#define _POSIX_C_SOURCE 200809L
#include <cbor.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { hex_digits_of_a_byte = 2, bits_of_a_hex_digit = 4, first_printable_character = 0x20, not_a_hex_digit = -1 };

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

static void print_hex(const unsigned char *bytes, size_t length)
{
    for (size_t at = 0; at < length; ++at)
        printf("%02x", bytes[at]);
}

static void print_json_text(const unsigned char *bytes, size_t length)
{
    for (size_t at = 0; at < length; ++at) {
        if (bytes[at] == '"' || bytes[at] == '\\')
            printf("\\%c", bytes[at]);
        else if (bytes[at] < first_printable_character)
            printf("\\u%04x", bytes[at]);
        else
            putchar(bytes[at]);
    }
}

static void print_neutral(const cbor_item_t *item);

static void print_float(const cbor_item_t *item)
{
    if (cbor_float_get_width(item) == CBOR_FLOAT_16) {
        const _Float16 half = (_Float16)cbor_float_get_float2(item);
        uint16_t bits;
        memcpy(&bits, &half, sizeof bits);
        printf("{\"float16\": \"%04" PRIx16 "\"}", bits);
    } else if (cbor_float_get_width(item) == CBOR_FLOAT_32) {
        const float single = cbor_float_get_float4(item);
        uint32_t bits;
        memcpy(&bits, &single, sizeof bits);
        printf("{\"float32\": \"%08" PRIx32 "\"}", bits);
    } else {
        const double value = cbor_float_get_float8(item);
        uint64_t bits;
        memcpy(&bits, &value, sizeof bits);
        printf("{\"float64\": \"%016" PRIx64 "\"}", bits);
    }
}

static void print_simple(const cbor_item_t *item)
{
    const uint8_t value = cbor_ctrl_value(item);
    if (value == CBOR_CTRL_FALSE)
        printf("false");
    else if (value == CBOR_CTRL_TRUE)
        printf("true");
    else if (value == CBOR_CTRL_NULL)
        printf("null");
    else if (value == CBOR_CTRL_UNDEF)
        printf("{\"undefined\": true}");
    else
        printf("{\"simple\": %u}", (unsigned)value);
}

static void print_neutral(const cbor_item_t *item)
{
    switch (cbor_typeof(item)) {
    case CBOR_TYPE_UINT:
        printf("{\"int\": \"%" PRIu64 "\"}", cbor_get_int(item));
        break;
    case CBOR_TYPE_NEGINT:
        if (cbor_get_int(item) == UINT64_MAX)
            printf("{\"int\": \"-18446744073709551616\"}");
        else
            printf("{\"int\": \"-%" PRIu64 "\"}", cbor_get_int(item) + 1);
        break;
    case CBOR_TYPE_BYTESTRING:
        printf("{\"bstr\": \"");
        if (cbor_bytestring_is_definite(item))
            print_hex(cbor_bytestring_handle(item), cbor_bytestring_length(item));
        else
            for (size_t at = 0; at < cbor_bytestring_chunk_count(item); ++at) {
                const cbor_item_t *chunk = cbor_bytestring_chunks_handle(item)[at];
                print_hex(cbor_bytestring_handle(chunk), cbor_bytestring_length(chunk));
            }
        printf("\"}");
        break;
    case CBOR_TYPE_STRING:
        printf("{\"tstr\": \"");
        if (cbor_string_is_definite(item))
            print_json_text(cbor_string_handle(item), cbor_string_length(item));
        else
            for (size_t at = 0; at < cbor_string_chunk_count(item); ++at) {
                const cbor_item_t *chunk = cbor_string_chunks_handle(item)[at];
                print_json_text(cbor_string_handle(chunk), cbor_string_length(chunk));
            }
        printf("\"}");
        break;
    case CBOR_TYPE_ARRAY:
        printf("{\"array\": [");
        for (size_t at = 0; at < cbor_array_size(item); ++at) {
            if (at != 0)
                printf(", ");
            print_neutral(cbor_array_handle(item)[at]);
        }
        printf("]}");
        break;
    case CBOR_TYPE_MAP:
        printf("{\"map\": [");
        for (size_t at = 0; at < cbor_map_size(item); ++at) {
            printf(at != 0 ? ", [" : "[");
            print_neutral(cbor_map_handle(item)[at].key);
            printf(", ");
            print_neutral(cbor_map_handle(item)[at].value);
            printf("]");
        }
        printf("]}");
        break;
    case CBOR_TYPE_TAG: {
        cbor_item_t *content = cbor_tag_item(item);
        printf("{\"tag\": \"%" PRIu64 "\", \"value\": ", cbor_tag_value(item));
        print_neutral(content);
        printf("}");
        cbor_decref(&content);
        break;
    }
    case CBOR_TYPE_FLOAT_CTRL:
        if (cbor_float_ctrl_is_ctrl(item))
            print_simple(item);
        else
            print_float(item);
        break;
    }
}

static const char *name_of_error(cbor_error_code code)
{
    switch (code) {
    case CBOR_ERR_NONE:
        return "CBOR_ERR_NONE";
    case CBOR_ERR_NOTENOUGHDATA:
        return "CBOR_ERR_NOTENOUGHDATA";
    case CBOR_ERR_NODATA:
        return "CBOR_ERR_NODATA";
    case CBOR_ERR_MALFORMATED:
        return "CBOR_ERR_MALFORMATED";
    case CBOR_ERR_MEMERROR:
        return "CBOR_ERR_MEMERROR";
    case CBOR_ERR_SYNTAXERROR:
        return "CBOR_ERR_SYNTAXERROR";
    }
    return "an error code that cbor/data.h does not name";
}

static void decode_and_print(const char *name, const char *hex)
{
    const size_t digits = strlen(hex);
    const size_t length = digits / hex_digits_of_a_byte;
    unsigned char *bytes = malloc(length + 1);
    if (bytes == NULL) {
        fprintf(stderr, "no memory for the item %s\n", name);
        exit(EXIT_FAILURE);
    }
    int is_hex = digits % hex_digits_of_a_byte == 0;
    for (size_t at = 0; is_hex && at < length; ++at) {
        const int high = value_of_hex_digit(hex[hex_digits_of_a_byte * at]);
        const int low = value_of_hex_digit(hex[hex_digits_of_a_byte * at + 1]);
        is_hex = high != not_a_hex_digit && low != not_a_hex_digit;
        bytes[at] = (unsigned char)(is_hex ? high << bits_of_a_hex_digit | low : 0);
    }
    if (!is_hex) {
        printf("%s error the line holds no hex\n", name);
        free(bytes);
        return;
    }
    struct cbor_load_result result;
    cbor_item_t *item = cbor_load(bytes, length, &result);
    if (item == NULL) {
        printf("%s error %s at byte %zu\n", name, name_of_error(result.error.code), result.error.position);
    } else if (result.read != length) {
        printf("%s error cbor_load read %zu of %zu bytes\n", name, result.read, length);
    } else {
        printf("%s ", name);
        print_neutral(item);
        printf("\n");
    }
    if (item != NULL)
        cbor_decref(&item);
    free(bytes);
}

int main(void)
{
    char *line = NULL;
    size_t capacity = 0;
    while (getline(&line, &capacity, stdin) != -1) {
        const char *separators = " \t\r\n";
        char *rest = NULL;
        const char *name = strtok_r(line, separators, &rest);
        const char *hex = strtok_r(NULL, separators, &rest);
        if (name == NULL)
            continue;
        if (hex == NULL)
            printf("%s error the line holds no hex\n", name);
        else
            decode_and_print(name, hex);
    }
    free(line);
    return EXIT_SUCCESS;
}
