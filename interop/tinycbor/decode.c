/* Reads lines "name hex" and prints "name <the item that tinycbor walked, in the neutral form>" or
 * "name error <text>". */
#define _POSIX_C_SOURCE 200809L
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <tinycbor/cbor.h>

enum { deepest_nesting = 256 };

static int value_of_hex_digit(char digit)
{
	if (digit >= '0' && digit <= '9')
		return digit - '0';
	if (digit >= 'a' && digit <= 'f')
		return digit - 'a' + 10;
	if (digit >= 'A' && digit <= 'F')
		return digit - 'A' + 10;
	return -1;
}

static bool hex_becomes_bytes(const char *hex, size_t length, uint8_t *bytes)
{
	if (length % 2 != 0)
		return false;
	for (size_t at = 0; at < length; at += 2) {
		int high = value_of_hex_digit(hex[at]), low = value_of_hex_digit(hex[at + 1]);
		if (high < 0 || low < 0)
			return false;
		bytes[at / 2] = (uint8_t)(high * 16 + low);
	}
	return true;
}

static void print_hex(FILE *out, const uint8_t *bytes, size_t length)
{
	for (size_t at = 0; at < length; at++)
		fprintf(out, "%02x", bytes[at]);
}

/* tinycbor checks no UTF-8 unless cbor_value_validate runs, and a line that is not UTF-8 ends the whole run. */
static bool text_is_utf8(const uint8_t *text, size_t length)
{
	size_t at = 0;
	while (at < length) {
		uint8_t first = text[at];
		size_t more = first < 0x80 ? 0 : first >= 0xc2 && first <= 0xdf ? 1 : first >= 0xe0 && first <= 0xef ? 2 :
			first >= 0xf0 && first <= 0xf4 ? 3 : length;
		if (more > length - at - 1)
			return false;
		for (size_t k = 1; k <= more; k++)
			if ((text[at + k] & 0xc0) != 0x80)
				return false;
		if (more >= 2) {
			uint8_t second = text[at + 1];
			if ((first == 0xe0 && second < 0xa0) || (first == 0xed && second > 0x9f) ||
			    (first == 0xf0 && second < 0x90) || (first == 0xf4 && second > 0x8f))
				return false;
		}
		at += more + 1;
	}
	return true;
}

static void print_json_string(FILE *out, const uint8_t *text, size_t length)
{
	fputc('"', out);
	for (size_t at = 0; at < length; at++) {
		uint8_t byte = text[at];
		if (byte == '"' || byte == '\\')
			fprintf(out, "\\%c", byte);
		else if (byte < 0x20)
			fprintf(out, "\\u%04x", byte);
		else
			fputc(byte, out);
	}
	fputc('"', out);
}

static CborError print_the_item_and_advance(FILE *out, CborValue *it, int depth);

static CborError print_the_container_and_advance(FILE *out, CborValue *it, int depth)
{
	bool is_map = cbor_value_is_map(it);
	CborValue inside;
	CborError error = cbor_value_enter_container(it, &inside);
	if (error)
		return error;
	fputs(is_map ? "{\"map\": [" : "{\"array\": [", out);
	for (bool first = true; !cbor_value_at_end(&inside); first = false) {
		if (!first)
			fputs(", ", out);
		if (is_map)
			fputc('[', out);
		error = print_the_item_and_advance(out, &inside, depth);
		if (error)
			return error;
		if (is_map) {
			if (cbor_value_at_end(&inside))
				return CborErrorUnexpectedEOF;
			fputs(", ", out);
			error = print_the_item_and_advance(out, &inside, depth);
			if (error)
				return error;
			fputc(']', out);
		}
	}
	fputs("]}", out);
	return cbor_value_leave_container(it, &inside);
}

static CborError print_the_item_and_advance(FILE *out, CborValue *it, int depth)
{
	if (depth >= deepest_nesting)
		return CborErrorNestingTooDeep;
	switch (cbor_value_get_type(it)) {
	case CborIntegerType: {
		uint64_t raw;
		cbor_value_get_raw_integer(it, &raw);
		if (cbor_value_is_unsigned_integer(it))
			fprintf(out, "{\"int\": \"%" PRIu64 "\"}", raw);
		else if (raw == UINT64_MAX)
			fputs("{\"int\": \"-18446744073709551616\"}", out);
		else
			fprintf(out, "{\"int\": \"-%" PRIu64 "\"}", raw + 1);
		return cbor_value_advance_fixed(it);
	}
	case CborByteStringType: {
		uint8_t *bytes;
		size_t length;
		CborError error = cbor_value_dup_byte_string(it, &bytes, &length, it);
		if (error)
			return error;
		fputs("{\"bstr\": \"", out);
		print_hex(out, bytes, length);
		fputs("\"}", out);
		free(bytes);
		return CborNoError;
	}
	case CborTextStringType: {
		char *text;
		size_t length;
		CborError error = cbor_value_dup_text_string(it, &text, &length, it);
		if (error)
			return error;
		if (text_is_utf8((const uint8_t *)text, length)) {
			fputs("{\"tstr\": ", out);
			print_json_string(out, (const uint8_t *)text, length);
			fputc('}', out);
		} else {
			fputs("{\"text_that_is_not_utf8\": \"", out);
			print_hex(out, (const uint8_t *)text, length);
			fputs("\"}", out);
		}
		free(text);
		return CborNoError;
	}
	case CborArrayType:
	case CborMapType:
		return print_the_container_and_advance(out, it, depth + 1);
	case CborTagType: {
		CborTag tag;
		cbor_value_get_tag(it, &tag);
		CborError error = cbor_value_advance_fixed(it);
		if (error)
			return error;
		fprintf(out, "{\"tag\": \"%" PRIu64 "\", \"value\": ", (uint64_t)tag);
		error = print_the_item_and_advance(out, it, depth + 1);
		fputc('}', out);
		return error;
	}
	case CborSimpleType: {
		uint8_t simple;
		cbor_value_get_simple_type(it, &simple);
		fprintf(out, "{\"simple\": %u}", (unsigned)simple);
		return cbor_value_advance_fixed(it);
	}
	case CborBooleanType: {
		bool boolean;
		cbor_value_get_boolean(it, &boolean);
		fputs(boolean ? "true" : "false", out);
		return cbor_value_advance_fixed(it);
	}
	case CborNullType:
		fputs("null", out);
		return cbor_value_advance_fixed(it);
	case CborUndefinedType:
		fputs("{\"undefined\": true}", out);
		return cbor_value_advance_fixed(it);
	case CborHalfFloatType: {
		uint16_t bits;
		cbor_value_get_half_float(it, &bits);
		fprintf(out, "{\"float16\": \"%04" PRIx16 "\"}", bits);
		return cbor_value_advance_fixed(it);
	}
	case CborFloatType: {
		float value;
		uint32_t bits;
		cbor_value_get_float(it, &value);
		memcpy(&bits, &value, sizeof bits);
		fprintf(out, "{\"float32\": \"%08" PRIx32 "\"}", bits);
		return cbor_value_advance_fixed(it);
	}
	case CborDoubleType: {
		double value;
		uint64_t bits;
		cbor_value_get_double(it, &value);
		memcpy(&bits, &value, sizeof bits);
		fprintf(out, "{\"float64\": \"%016" PRIx64 "\"}", bits);
		return cbor_value_advance_fixed(it);
	}
	case CborInvalidType:
		break;
	}
	return CborErrorUnknownType;
}

int main(void)
{
	char *line = NULL;
	size_t capacity = 0;
	ssize_t length;
	while ((length = getline(&line, &capacity, stdin)) >= 0) {
		const char *blanks = " \t\r\n";
		char *name = line + strspn(line, blanks);
		size_t name_length = strcspn(name, blanks);
		char *hex = name + name_length + strspn(name + name_length, blanks);
		size_t hex_length = strcspn(hex, blanks);
		if (name_length == 0)
			continue;
		name[name_length] = '\0';
		size_t size = hex_length / 2;
		uint8_t *item = malloc(size + 1);
		char *neutral = NULL;
		size_t neutral_length = 0;
		FILE *out = item ? open_memstream(&neutral, &neutral_length) : NULL;
		if (!out) {
			perror("decode");
			return EXIT_FAILURE;
		}
		if (!hex_becomes_bytes(hex, hex_length, item)) {
			printf("%s error the input is not hex\n", name);
		} else {
			CborParser parser;
			CborValue it;
			CborError error = cbor_parser_init(item, size, 0, &parser, &it);
			if (!error)
				error = print_the_item_and_advance(out, &it, 0);
			if (fflush(out) != 0) {
				perror("decode");
				return EXIT_FAILURE;
			}
			if (error)
				printf("%s error %s\n", name, cbor_error_string(error));
			else
				printf("%s %s\n", name, neutral);
		}
		fclose(out);
		free(neutral);
		free(item);
	}
	free(line);
	return EXIT_SUCCESS;
}
