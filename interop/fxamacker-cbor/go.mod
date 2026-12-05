// The module of the two drivers. The replace lines take both libraries from the packages of the image.
module interop/fxamacker-cbor

go 1.27

require github.com/fxamacker/cbor/v2 v2.9.6

require github.com/x448/float16 v0.8.4

replace github.com/fxamacker/cbor/v2 => /usr/share/gocode/src/github.com/fxamacker/cbor

replace github.com/x448/float16 => /usr/share/gocode/src/github.com/x448/float16
