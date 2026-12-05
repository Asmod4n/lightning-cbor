/* Writes each case of direction "read" with the CborEncoder of tinycbor in its default configuration: "name hex",
 * or "name cannot <reason>". The image has no JSON library for C, so this file reads cases.json itself. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tinycbor/cbor.h>

enum { deepest_nesting = 256, most_bytes_of_an_item = 65536, bytes_of_a_read = 65536 };

enum json_kind { json_null, json_false, json_true, json_number, json_string, json_array, json_object };

struct json {
	enum json_kind kind;
	const char *text;
	size_t length;
	const char *name;
	size_t name_length;
	const struct json *first;
	const struct json *next;
	size_t count;
};

struct reader {
	const char *at;
	const char *end;
};

static void end_with(const char *message)
{
	fprintf(stderr, "encode: %s\n", message);
	exit(EXIT_FAILURE);
}

static void *allocate(size_t size)
{
	void *memory = calloc(1, size);
	if (!memory)
		end_with("no memory");
	return memory;
}

static void skip_blanks(struct reader *r)
{
	while (r->at < r->end && strchr(" \t\r\n", *r->at) && *r->at != '\0')
		r->at++;
}

static bool the_next_is(struct reader *r, const char *word)
{
	size_t length = strlen(word);
	if ((size_t)(r->end - r->at) < length || memcmp(r->at, word, length) != 0)
		return false;
	r->at += length;
	return true;
}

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

static bool read_four_hex_digits(struct reader *r, uint32_t *unit)
{
	enum { digits = 4 };
	if (r->end - r->at < digits)
		return false;
	*unit = 0;
	for (int k = 0; k < digits; k++) {
		int digit = value_of_hex_digit(r->at[k]);
		if (digit < 0)
			return false;
		*unit = *unit * 16 + (uint32_t)digit;
	}
	r->at += digits;
	return true;
}

static size_t write_utf8(char *to, uint32_t point)
{
	if (point < 0x80) {
		to[0] = (char)point;
		return 1;
	}
	if (point < 0x800) {
		to[0] = (char)(0xc0 | point >> 6);
		to[1] = (char)(0x80 | (point & 0x3f));
		return 2;
	}
	if (point < 0x10000) {
		to[0] = (char)(0xe0 | point >> 12);
		to[1] = (char)(0x80 | (point >> 6 & 0x3f));
		to[2] = (char)(0x80 | (point & 0x3f));
		return 3;
	}
	to[0] = (char)(0xf0 | point >> 18);
	to[1] = (char)(0x80 | (point >> 12 & 0x3f));
	to[2] = (char)(0x80 | (point >> 6 & 0x3f));
	to[3] = (char)(0x80 | (point & 0x3f));
	return 4;
}

/* The text of a JSON string is never longer than its source, so the source length is the size of the copy. */
static bool read_string(struct reader *r, const char **text, size_t *length)
{
	if (!the_next_is(r, "\""))
		return false;
	const char *close = r->at;
	while (close < r->end && *close != '"')
		close += *close == '\\' && r->end - close > 1 ? 2 : 1;
	if (close >= r->end)
		return false;
	char *copy = allocate((size_t)(close - r->at) + 1);
	size_t used = 0;
	while (r->at < close) {
		char c = *r->at++;
		if (c != '\\') {
			copy[used++] = c;
			continue;
		}
		char escape = *r->at++;
		const char *names = "\"\\/bfnrt", *found = escape ? strchr(names, escape) : NULL;
		uint32_t point, low;
		if (found) {
			copy[used++] = "\"\\/\b\f\n\r\t"[found - names];
		} else if (escape == 'u' && read_four_hex_digits(&(struct reader){r->at, close}, &point)) {
			r->at += 4;
			if (point >= 0xd800 && point <= 0xdbff) {
				struct reader second = {r->at, close};
				if (!the_next_is(&second, "\\u") || !read_four_hex_digits(&second, &low) || low < 0xdc00 || low > 0xdfff)
					return false;
				r->at = second.at;
				point = 0x10000 + ((point - 0xd800) << 10) + (low - 0xdc00);
			} else if (point >= 0xdc00 && point <= 0xdfff) {
				return false;
			}
			used += write_utf8(copy + used, point);
		} else {
			return false;
		}
	}
	r->at = close + 1;
	*text = copy;
	*length = used;
	return true;
}

static struct json *read_value(struct reader *r, int depth)
{
	struct json *value = allocate(sizeof *value);
	skip_blanks(r);
	if (depth >= deepest_nesting || r->at >= r->end)
		return NULL;
	if (the_next_is(r, "null")) {
		value->kind = json_null;
	} else if (the_next_is(r, "false")) {
		value->kind = json_false;
	} else if (the_next_is(r, "true")) {
		value->kind = json_true;
	} else if (*r->at == '"') {
		value->kind = json_string;
		if (!read_string(r, &value->text, &value->length))
			return NULL;
	} else if (*r->at == '[' || *r->at == '{') {
		bool is_object = *r->at++ == '{';
		const char *close = is_object ? "}" : "]";
		const struct json **link = &value->first;
		value->kind = is_object ? json_object : json_array;
		skip_blanks(r);
		while (!the_next_is(r, close)) {
			if (value->count != 0 && !the_next_is(r, ","))
				return NULL;
			const char *name = NULL;
			size_t name_length = 0;
			if (is_object) {
				skip_blanks(r);
				if (!read_string(r, &name, &name_length))
					return NULL;
				skip_blanks(r);
				if (!the_next_is(r, ":"))
					return NULL;
			}
			struct json *member = read_value(r, depth + 1);
			if (!member)
				return NULL;
			member->name = name;
			member->name_length = name_length;
			*link = member;
			link = &member->next;
			value->count++;
			skip_blanks(r);
		}
	} else {
		const char *start = r->at;
		while (r->at < r->end && *r->at != '\0' && strchr("+-.0123456789Ee", *r->at))
			r->at++;
		if (r->at == start)
			return NULL;
		char *copy = allocate((size_t)(r->at - start) + 1);
		memcpy(copy, start, (size_t)(r->at - start));
		value->kind = json_number;
		value->text = copy;
		value->length = (size_t)(r->at - start);
	}
	return value;
}

static bool the_name_is(const struct json *member, const char *name)
{
	return member->name && member->name_length == strlen(name) && memcmp(member->name, name, member->name_length) == 0;
}

static const struct json *member_of(const struct json *object, const char *name)
{
	if (object->kind != json_object)
		return NULL;
	for (const struct json *member = object->first; member; member = member->next)
		if (the_name_is(member, name))
			return member;
	return NULL;
}

static bool the_text_is(const struct json *value, const char *text)
{
	return value && value->kind == json_string && value->length == strlen(text) && memcmp(value->text, text, value->length) == 0;
}

static bool decimal_becomes_u64(const char *text, size_t length, uint64_t *number)
{
	enum { base = 10 };
	if (length == 0)
		return false;
	*number = 0;
	for (size_t at = 0; at < length; at++) {
		if (text[at] < '0' || text[at] > '9')
			return false;
		uint64_t digit = (uint64_t)(text[at] - '0');
		if (*number > (UINT64_MAX - digit) / base)
			return false;
		*number = *number * base + digit;
	}
	return true;
}

static bool hex_becomes_bytes(const struct json *hex, uint8_t **bytes, size_t *size)
{
	if (hex->kind != json_string || hex->length % 2 != 0)
		return false;
	*size = hex->length / 2;
	*bytes = allocate(*size + 1);
	for (size_t at = 0; at < hex->length; at += 2) {
		int high = value_of_hex_digit(hex->text[at]), low = value_of_hex_digit(hex->text[at + 1]);
		if (high < 0 || low < 0)
			return false;
		(*bytes)[at / 2] = (uint8_t)(high * 16 + low);
	}
	return true;
}

static bool hex_becomes_bits(const struct json *hex, size_t width, uint64_t *bits)
{
	uint8_t *bytes;
	size_t size;
	if (!hex_becomes_bytes(hex, &bytes, &size) || size != width)
		return false;
	*bits = 0;
	for (size_t at = 0; at < size; at++)
		*bits = *bits << 8 | bytes[at];
	free(bytes);
	return true;
}

static const char *reason_of(CborError error)
{
	return error ? cbor_error_string(error) : NULL;
}

/* Returns NULL, or the reason why the value is not written. */
static const char *encode_the_value(CborEncoder *encoder, const struct json *value, int depth)
{
	if (depth >= deepest_nesting)
		return "the case nests too deep for this driver";
	if (value->kind == json_null)
		return reason_of(cbor_encode_null(encoder));
	if (value->kind == json_true || value->kind == json_false)
		return reason_of(cbor_encode_boolean(encoder, value->kind == json_true));
	if (value->kind != json_object)
		return "the neutral form has no such JSON value";
	const struct json *content = value->first;
	while (content && the_name_is(content, "value"))
		content = content->next;
	if (!content)
		return "the object names no kind";
	if (the_name_is(content, "int")) {
		const char *negative_two_to_the_64 = "-18446744073709551616";
		bool negative = content->kind == json_string && content->length > 0 && content->text[0] == '-';
		uint64_t magnitude;
		if (the_text_is(content, negative_two_to_the_64))
			return reason_of(cbor_encode_negative_int(encoder, 0));
		if (content->kind != json_string || !decimal_becomes_u64(content->text + negative, content->length - negative, &magnitude) ||
		    (negative && magnitude == 0))
			return "the integer has no major type 0 or 1";
		return reason_of(negative ? cbor_encode_negative_int(encoder, magnitude) : cbor_encode_uint(encoder, magnitude));
	}
	if (the_name_is(content, "float16")) {
		uint64_t bits;
		if (!hex_becomes_bits(content, sizeof(uint16_t), &bits))
			return "the case holds no float16";
		return reason_of(cbor_encode_half_float(encoder, &(uint16_t){(uint16_t)bits}));
	}
	if (the_name_is(content, "float32")) {
		uint64_t bits;
		float number;
		if (!hex_becomes_bits(content, sizeof number, &bits))
			return "the case holds no float32";
		memcpy(&number, &(uint32_t){(uint32_t)bits}, sizeof number);
		return reason_of(cbor_encode_float(encoder, number));
	}
	if (the_name_is(content, "float64")) {
		uint64_t bits;
		double number;
		if (!hex_becomes_bits(content, sizeof number, &bits))
			return "the case holds no float64";
		memcpy(&number, &bits, sizeof number);
		return reason_of(cbor_encode_double(encoder, number));
	}
	if (the_name_is(content, "bstr")) {
		uint8_t *bytes;
		size_t size;
		if (!hex_becomes_bytes(content, &bytes, &size))
			return "the case holds no hex";
		CborError error = cbor_encode_byte_string(encoder, bytes, size);
		free(bytes);
		return reason_of(error);
	}
	if (the_name_is(content, "tstr")) {
		if (content->kind != json_string)
			return "the case holds no text";
		return reason_of(cbor_encode_text_string(encoder, content->text, content->length));
	}
	if (the_name_is(content, "array") || the_name_is(content, "map")) {
		bool is_map = the_name_is(content, "map");
		CborEncoder inside;
		if (content->kind != json_array)
			return "the case holds no list";
		CborError error = is_map ? cbor_encoder_create_map(encoder, &inside, content->count) :
					   cbor_encoder_create_array(encoder, &inside, content->count);
		if (error)
			return reason_of(error);
		for (const struct json *member = content->first; member; member = member->next) {
			const char *reason;
			if (!is_map) {
				reason = encode_the_value(&inside, member, depth + 1);
			} else if (member->kind != json_array || member->count != 2) {
				reason = "the case holds no pair";
			} else {
				reason = encode_the_value(&inside, member->first, depth + 1);
				if (!reason)
					reason = encode_the_value(&inside, member->first->next, depth + 1);
			}
			if (reason)
				return reason;
		}
		return reason_of(cbor_encoder_close_container(encoder, &inside));
	}
	if (the_name_is(content, "tag")) {
		const struct json *tagged = member_of(value, "value");
		uint64_t number;
		if (content->kind != json_string || !decimal_becomes_u64(content->text, content->length, &number) || !tagged)
			return "the case holds no tag number with a value";
		CborError error = cbor_encode_tag(encoder, number);
		return error ? reason_of(error) : encode_the_value(encoder, tagged, depth + 1);
	}
	if (the_name_is(content, "undefined"))
		return reason_of(cbor_encode_undefined(encoder));
	if (the_name_is(content, "simple")) {
		uint64_t number;
		if (content->kind != json_number || !decimal_becomes_u64(content->text, content->length, &number) || number > UINT8_MAX)
			return "the case holds no number of a simple value";
		return reason_of(cbor_encode_simple_value(encoder, (uint8_t)number));
	}
	return "the neutral form has no such kind";
}

int main(int argc, char **argv)
{
	if (argc != 2)
		end_with("usage: encode <cases.json>");
	FILE *file = fopen(argv[1], "rb");
	if (!file)
		end_with("cases.json does not open");
	char *text = NULL;
	size_t size = 0, got;
	do {
		text = realloc(text, size + bytes_of_a_read);
		if (!text)
			end_with("no memory");
		got = fread(text + size, 1, bytes_of_a_read, file);
		size += got;
	} while (got != 0);
	fclose(file);
	struct reader r = {text, text + size};
	const struct json *all = read_value(&r, 0);
	const struct json *cases = all ? member_of(all, "cases") : NULL;
	if (!cases || cases->kind != json_array)
		end_with("cases.json is not JSON with a list of cases");
	static uint8_t item[most_bytes_of_an_item];
	for (const struct json *one = cases->first; one; one = one->next) {
		const struct json *name = member_of(one, "name"), *value = member_of(one, "value");
		if (!name || name->kind != json_string || !value)
			end_with("a case has no name or no value");
		if (!the_text_is(member_of(one, "direction"), "read"))
			continue;
		CborEncoder encoder;
		cbor_encoder_init(&encoder, item, sizeof item, 0);
		const char *reason = encode_the_value(&encoder, value, 0);
		if (reason) {
			printf("%s cannot %s\n", name->text, reason);
			continue;
		}
		printf("%s ", name->text);
		size_t length = cbor_encoder_get_buffer_size(&encoder, item);
		for (size_t at = 0; at < length; at++)
			printf("%02x", item[at]);
		printf("\n");
	}
	return EXIT_SUCCESS;
}
