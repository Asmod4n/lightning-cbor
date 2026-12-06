// Reads lines "name hex" on stdin, decodes each item with QCBOR in its default configuration, and prints
// "name <neutral JSON on one line>" or "name error <the QCBOR error> for <hex>".
#define _POSIX_C_SOURCE 200809L
#include <qcbor/qcbor_decode.h>

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    hex_digits_of_a_byte = 2,
    bits_of_a_hex_digit = 4,
    not_a_hex_digit = -1,
    first_printable_character = 0x20,
    no_nesting_level = 0
};

struct walk {
    QCBORDecodeContext *decoder;
    FILE *out;
    QCBORError error;
};

static uint8_t print_item(struct walk *walk, const QCBORItem *item);

static _Noreturn void end_with(const char *message)
{
    fprintf(stderr, "decode: %s\n", message);
    exit(EXIT_FAILURE);
}

static int value_of_hex_digit(char digit)
{
    if (digit >= '0' && digit <= '9')
        return digit - '0';
    if (digit >= 'a' && digit <= 'f')
        return digit - 'a' + 0xa;
    if (digit >= 'A' && digit <= 'F')
        return digit - 'A' + 0xa;
    return not_a_hex_digit;
}

static bool read_hex(uint8_t *bytes, const char *hex, size_t digits)
{
    if (digits % hex_digits_of_a_byte != 0)
        return false;
    for (size_t at = 0; at < digits; at += hex_digits_of_a_byte) {
        const int high = value_of_hex_digit(hex[at]);
        const int low = value_of_hex_digit(hex[at + 1]);
        if (high == not_a_hex_digit || low == not_a_hex_digit)
            return false;
        bytes[at / hex_digits_of_a_byte] = (uint8_t)(high << bits_of_a_hex_digit | low);
    }
    return true;
}

static void print_hex(FILE *out, UsefulBufC bytes)
{
    const uint8_t *byte = bytes.ptr;
    for (size_t at = 0; at < bytes.len; at++)
        fprintf(out, "%02x", byte[at]);
}

static void print_json_string(FILE *out, UsefulBufC text)
{
    const unsigned char *character = text.ptr;
    fputc('"', out);
    for (size_t at = 0; at < text.len; at++) {
        const unsigned char c = character[at];
        if (c == '"' || c == '\\')
            fprintf(out, "\\%c", c);
        else if (c < first_printable_character)
            fprintf(out, "\\u%04x", c);
        else
            fputc(c, out);
    }
    fputc('"', out);
}

static void print_the_bits_of_a_double(FILE *out, double number)
{
    uint64_t bits;
    memcpy(&bits, &number, sizeof bits);
    fprintf(out, "%016" PRIx64, bits);
}

static void print_the_bits_of_a_float(FILE *out, float number)
{
    uint32_t bits;
    memcpy(&bits, &number, sizeof bits);
    fprintf(out, "%08" PRIx32, bits);
}

static void print_label(FILE *out, const QCBORItem *item)
{
    switch (item->uLabelType) {
    case QCBOR_TYPE_INT64:
        fprintf(out, "{\"int\": \"%" PRId64 "\"}", item->label.int64);
        break;
    case QCBOR_TYPE_UINT64:
        fprintf(out, "{\"int\": \"%" PRIu64 "\"}", item->label.uint64);
        break;
    case QCBOR_TYPE_TEXT_STRING:
        fputs("{\"tstr\": ", out);
        print_json_string(out, item->label.string);
        fputc('}', out);
        break;
    case QCBOR_TYPE_BYTE_STRING:
        fputs("{\"bstr\": \"", out);
        print_hex(out, item->label.string);
        fputs("\"}", out);
        break;
    default:
        fprintf(out, "{\"unknown\": \"QCBOR label type %u\"}", (unsigned)item->uLabelType);
    }
}

static uint8_t print_members(struct walk *walk, const QCBORItem *item)
{
    const bool is_map = item->uDataType == QCBOR_TYPE_MAP;
    uint8_t next_level = item->uNextNestLevel;
    bool is_first = true;
    fputs(is_map ? "{\"map\": [" : "{\"array\": [", walk->out);
    while (next_level > item->uNestingLevel) {
        QCBORItem member;
        walk->error = QCBORDecode_GetNext(walk->decoder, &member);
        if (walk->error != QCBOR_SUCCESS)
            return no_nesting_level;
        if (!is_first)
            fputs(", ", walk->out);
        is_first = false;
        if (is_map) {
            fputc('[', walk->out);
            print_label(walk->out, &member);
            fputs(", ", walk->out);
        }
        next_level = print_item(walk, &member);
        if (is_map)
            fputc(']', walk->out);
    }
    fputs("]}", walk->out);
    return next_level;
}

static uint8_t print_content(struct walk *walk, const QCBORItem *item)
{
    FILE *out = walk->out;
    switch (item->uDataType) {
    case QCBOR_TYPE_INT64:
        fprintf(out, "{\"int\": \"%" PRId64 "\"}", item->val.int64);
        break;
    case QCBOR_TYPE_UINT64:
        fprintf(out, "{\"int\": \"%" PRIu64 "\"}", item->val.uint64);
        break;
    case QCBOR_TYPE_DOUBLE:
        fputs("{\"float\": \"", out);
        print_the_bits_of_a_double(out, item->val.dfnum);
        fputs("\"}", out);
        break;
    case QCBOR_TYPE_FLOAT:
        fputs("{\"float32\": \"", out);
        print_the_bits_of_a_float(out, item->val.fnum);
        fputs("\"}", out);
        break;
    case QCBOR_TYPE_BYTE_STRING:
        fputs("{\"bstr\": \"", out);
        print_hex(out, item->val.string);
        fputs("\"}", out);
        break;
    case QCBOR_TYPE_POSBIGNUM:
    case QCBOR_TYPE_NEGBIGNUM:
        fprintf(out, "{\"tag\": \"%d\", \"value\": {\"bstr\": \"", item->uDataType == QCBOR_TYPE_POSBIGNUM ? 2 : 3);
        print_hex(out, item->val.bigNum);
        fputs("\"}}", out);
        break;
    case QCBOR_TYPE_TEXT_STRING:
        fputs("{\"tstr\": ", out);
        print_json_string(out, item->val.string);
        fputc('}', out);
        break;
    case QCBOR_TYPE_TRUE:
        fputs("true", out);
        break;
    case QCBOR_TYPE_FALSE:
        fputs("false", out);
        break;
    case QCBOR_TYPE_NULL:
        fputs("null", out);
        break;
    case QCBOR_TYPE_UNDEF:
        fputs("{\"undefined\": true}", out);
        break;
    case QCBOR_TYPE_UKNOWN_SIMPLE:
        fprintf(out, "{\"simple\": %u}", (unsigned)item->val.uSimple);
        break;
    case QCBOR_TYPE_DATE_EPOCH:
        if (item->val.epochDate.fSecondsFraction == 0)
            fprintf(out, "{\"time\": \"%" PRId64 "\"}", item->val.epochDate.nSeconds);
        else
            fprintf(out, "{\"time\": \"%.17g\"}", (double)item->val.epochDate.nSeconds + item->val.epochDate.fSecondsFraction);
        break;
    case QCBOR_TYPE_DAYS_EPOCH:
        fprintf(out, "{\"date\": \"%" PRId64 "\"}", item->val.epochDays);
        break;
    case QCBOR_TYPE_ARRAY:
    case QCBOR_TYPE_MAP:
        return print_members(walk, item);
    default:
        fprintf(out, "{\"unknown\": \"QCBOR type %u\"}", (unsigned)item->uDataType);
    }
    return item->uNextNestLevel;
}

static uint8_t print_item(struct walk *walk, const QCBORItem *item)
{
    uint32_t tags = 0;
    while (tags < QCBOR_MAX_TAGS_PER_ITEM && item->uTags[tags] != CBOR_TAG_INVALID16)
        tags++;
    for (uint32_t tag = tags; tag-- > 0;)
        fprintf(walk->out, "{\"tag\": \"%" PRIu64 "\", \"value\": ", QCBORDecode_GetNthTag(walk->decoder, item, tag));
    const uint8_t next_level = print_content(walk, item);
    for (uint32_t tag = 0; tag < tags; tag++)
        fputc('}', walk->out);
    return next_level;
}

static void print_the_line_of(const char *name, const char *hex, size_t digits)
{
    uint8_t *bytes = malloc(digits / hex_digits_of_a_byte + 1);
    char *json = NULL;
    size_t json_size = 0;
    FILE *out = open_memstream(&json, &json_size);
    if (bytes == NULL || out == NULL)
        end_with("no memory");
    if (!read_hex(bytes, hex, digits)) {
        printf("%s error the item is not hex\n", name);
    } else {
        QCBORDecodeContext decoder;
        QCBORItem item;
        struct walk walk = {&decoder, out, QCBOR_SUCCESS};
        QCBORDecode_Init(&decoder, (UsefulBufC){bytes, digits / hex_digits_of_a_byte}, QCBOR_DECODE_MODE_NORMAL);
        walk.error = QCBORDecode_GetNext(&decoder, &item);
        if (walk.error == QCBOR_SUCCESS)
            print_item(&walk, &item);
        if (walk.error == QCBOR_SUCCESS)
            walk.error = QCBORDecode_Finish(&decoder);
        if (fflush(out) != 0)
            end_with("no memory");
        if (walk.error == QCBOR_SUCCESS)
            printf("%s %s\n", name, json);
        else
            printf("%s error %s for %.*s\n", name, qcbor_err_to_str(walk.error), (int)digits, hex);
    }
    fclose(out);
    free(json);
    free(bytes);
}

int main(void)
{
    char *line = NULL;
    size_t capacity = 0;
    ssize_t length;
    while ((length = getline(&line, &capacity, stdin)) > 0) {
        line[strcspn(line, "\r\n")] = '\0';
        char *space = strchr(line, ' ');
        if (space == NULL) {
            printf("%s error the line has no item\n", line);
            continue;
        }
        *space = '\0';
        print_the_line_of(line, space + 1, strlen(space + 1));
    }
    free(line);
    return EXIT_SUCCESS;
}
