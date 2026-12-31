# Security

## Report a vulnerability

Please do not open a public issue. Write a private report:
<https://github.com/asmod4n/lightning-cbor/security/advisories/new>.

A report helps most with:

- the bytes that cause the fault, in hex,
- the type that they are read into,
- the compiler and its version.

A fault is every read or write outside of the memory of a value, a crash or an endless loop, caused by the bytes of a
message. Memory that grows far beyond the size of a message is one too.

## What the library checks, and what the program takes care of

Every read checks each length and each count of a message at run time, except the functions with `unverified` in their
name. A wrong use that the compiler can see does not compile, such as a view into a message that ends with the call.

The library does not check a rare wrong use at run time where every call would pay for the check. The program takes care
of these two cases:

- A view, such as a `std::string_view`, points into the message that it was read from. The message lives as long as the
  view, and nothing changes it. A `cbor::owning` holds the message and the value in one object, so the two live and end
  together. After it takes the next message or gives its message back, the program reads the value only after the next
  `decode`. A view that the program copied out of it is valid until then, and not longer; a program that needs the text
  for longer copies it into a `std::string`.
- The destination of `encode` is output only. No value holds a view into it, and a message with views into it is never
  the destination: a `std::vector` moves its bytes when it grows. A program that needs both copies the vector first.

## Supported versions

There is no release yet. A fix goes to the branch `dev`.
