# Errors

| What went wrong | How you see it |
|---|---|
| The input is wrong, or your buffer is too small | a value: `cbor::errc` in the result |
| CBOR cannot hold your value, or there is no more memory | an exception |
| The library is used in a wrong way | the program does not compile, where the compiler can see it |

## Errors as values

Every read gives a `cbor::decode_result`, and every write a `cbor::encode_result`. Both work the same way:

```cpp
sensor read;
const auto result = cbor::structs::decode(message, read);
if (result)
    use(read);
else if (result.ec == cbor::errc::unexpected_end)
    wait_for_more_bytes();
else
    std::println("{} at byte {}", std::error_code{result.ec}.message(), result.offset);
    // incorrect_type: the item has another type than the program asks for at byte 4
```

- `result.ec` is the kind of the error. As a `std::error_code` it has a text with its name.
- `result.offset` is the place of the error in the input, in bytes.
- After an error, the value of `decode` and `at_path` holds `T{}` and nothing of the wrong input.
- After an error, the output of `parse_edn` and `diagnose` holds what it held before.
- Give the result a name. `if (cbor::structs::decode(message, read))` does not compile.

You prefer an exception? `throw std::system_error{result.ec}` makes one.

### Kinds of error

**The message**

| `cbor::errc` | Meaning | What to do |
|---|---|---|
| `unexpected_end` | The input ends too early. | Read more bytes and try again, or refuse the message. |
| `not_well_formed` | The bytes are not CBOR. | Refuse the message. |
| `indefinite_length` | An item does not state its length at its start. | Refuse the message. |
| `duplicate_key` | A key stands twice in a map, or an element twice in a set. | Refuse the message. |
| `invalid_utf8` | A text is not UTF-8. | Refuse the message. |
| `shared_value_not_supported` | The message uses the tags 28 or 29. | Ask the sender for a message without them. |

**The message and your type do not fit**

| `cbor::errc` | Meaning | What to do |
|---|---|---|
| `incorrect_type` | The message holds another type than your member. | Compare your struct with the sender. |
| `result_out_of_range` | The number does not fit into your member. | Take a larger type, or refuse the message. |
| `key_not_found` | A member of your struct is missing in the message. | Make the member a `std::optional`, or refuse the message. |
| `path_not_found` | The message has no item at the path. | Handle it as "not there". |

**A text that your program gives**

| `cbor::errc` | Meaning | What to do |
|---|---|---|
| `not_valid_path` | The text is no path. | Show the place to the user. The offset is a place in the path. |
| `not_valid_edn` | The text is neither diagnostic notation nor JSON. | Show the place to the user. The offset is a place in the text. |
| `invalid_argument` | The text does not start with such a time, address or period. | Show it to the user. |
| `nested_too_deep` | More than 128 arrays, maps and tags inside each other, or a path of more than 32 steps. | Refuse the text or the message. |

**Your buffer**

| `cbor::errc` | Meaning | What to do |
|---|---|---|
| `value_too_large` | The value does not fit into your buffer. | Take a larger buffer, or a `std::vector`. |

### Which function gives which error

| Function | Kinds of error |
|---|---|
| `structs::decode` | all under "The message", and `incorrect_type`, `result_out_of_range`, `key_not_found` |
| `structs::at_path` | the same, and `path_not_found`. With a path at run time also `not_valid_path` and `nested_too_deep`. |
| `schema::decode` | `unexpected_end`, `incorrect_type`, `result_out_of_range`, `invalid_utf8` |
| `schema::at_path` | the same, and `path_not_found` |
| `schema::replace_at_path` | `unexpected_end`, `incorrect_type` |
| `doc_end` | `unexpected_end`, `not_well_formed`, `indefinite_length` |
| `diagnose` | the same, and `invalid_utf8`, `nested_too_deep` |
| `parse_edn`, `edn_stream_parser` | `not_valid_edn`, `unexpected_end`, `result_out_of_range`, `invalid_utf8`, `nested_too_deep` |
| `from_chars` | `invalid_argument`, `result_out_of_range` |
| `encode` into a buffer of a fixed size | `value_too_large` |
| `encode` into a `std::vector` | none |

`parse_edn` and `diagnose` always check UTF-8. `decode`, `at_path` and `encode` check a `std::u8string` in a hardened
build only, and they never check a `std::string`.

The functions with `unverified` in their name do not find each wrong message. Use them only for a peer that you
trust.

## Exceptions

| Exception | Who throws it | Reason |
|---|---|---|
| `std::bad_alloc` | every function that fills a container, a `std::string` or a `std::vector` | There is no more memory, or your `std::pmr` limit is reached. |
| `std::invalid_argument` | `encode` | A date that is not in the calendar, a `std::variant` with no value, an empty `cbor::data_item`, a `char32_t` that is no character, or a `std::u8string` that is not UTF-8 |
| `std::invalid_argument` | `parse_edn`, `diagnose` | The input lies in the output. |
| `std::length_error` | `schema::encode` | The item is longer than a `std::uint32_t` counts. |

Catch them, or the process ends. After an exception:

| Function | State |
|---|---|
| `encode` into a `std::vector`, `parse_edn`, `diagnose` | The output holds what it held before. |
| `edn_stream_parser` | The parser and the message hold what they held before. You can make the same call again. |
| `decode`, `at_path` | The value holds a part of the message. Do not use it. |

`encode` into a buffer of a fixed size and `doc_end` need no memory. A read into a value with no container needs none
either. In a build with `-fno-exceptions`, the process ends where an exception would be thrown. With `WITH_GMP`, GMP
itself ends the process when it finds no memory.
