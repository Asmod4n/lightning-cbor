// The driver of hildjj/node-cbor (JavaScript) in the bench across languages: decode into the generic value of the
// language (object, Array, string, number), and encode of that value.
// usage: node driver.js <message file> <warm-up milliseconds>
"use strict"
const fs = require("fs")
const cbor = require("cbor")
const { print_the_check, print_the_samples } = require("../samples.js")

const message = fs.readFileSync(process.argv[2])
const value = cbor.decodeFirstSync(message)
const encode = () => cbor.encodeOne(value, {highWaterMark: 2 * message.length})
print_the_check(value.logs, encode(), message)
print_the_samples("decode", process.argv[3], value.logs.length, () => cbor.decodeFirstSync(message))
print_the_samples("encode", process.argv[3], value.logs.length, encode)
