// The driver of kriszyp/cbor-x (JavaScript) in the bench across languages: decode into the generic value of the
// language (object, Array, string, number), and encode of that value, with the exports decode and encode, which
// the README names for standard CBOR. The package has no native part cbor-extract in this image.
// usage: node driver.mjs <message file> <warm-up milliseconds>
import fs from "node:fs"
import { createRequire } from "node:module"
import { decode, encode } from "/opt/cbor-x/node-index.js"

const { print_the_check, print_the_samples } = createRequire(import.meta.url)("../samples.js")
const message = fs.readFileSync(process.argv[2])
const value = decode(message)
print_the_check(value.logs, encode(value), message)
print_the_samples("decode", process.argv[3], value.logs.length, () => decode(message))
print_the_samples("encode", process.argv[3], value.logs.length, () => encode(value))
