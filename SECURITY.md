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

## Supported versions

There is no release yet. A fix goes to the branch `dev`.
