// Writes each case of direction "read" with node-cbor: "name hex", or "name cannot <reason>".
// The options of the encoder stand in partner.json with their reasons.
"use strict"
const fs = require("fs")
const cbor = require("cbor")

const OPTIONS = {collapseBigIntegers: true}
const MAJOR_TYPE_OF_A_FLOAT = 7
const BITS_UNDER_THE_MAJOR_TYPE = 5
const READ_A_FLOAT = {float16: "getFloat16", float32: "getFloat32", float64: "getFloat64"}

class Cannot extends Error {}

function encode(value) {
    return cbor.encodeOne(value, OPTIONS)
}

function float_of_bits(kind, hex) {
    const bytes = Buffer.from(hex, "hex")
    return new DataView(bytes.buffer, bytes.byteOffset, bytes.length)[READ_A_FLOAT[kind]](0)
}

function native(value) {
    if (value === null || typeof value === "boolean")
        return value
    const [kind, content] = Object.entries(value).find(([k]) => k !== "value")
    switch (kind) {
    case "int": {
        const integer = BigInt(content)
        return Number.isSafeInteger(Number(integer)) ? Number(integer) : integer
    }
    case "float16":
    case "float32":
    case "float64": {
        const number = float_of_bits(kind, content)
        if (encode(number)[0] >> BITS_UNDER_THE_MAJOR_TYPE !== MAJOR_TYPE_OF_A_FLOAT)
            throw new Cannot("the encoder writes a number with no fraction as an integer")
        return number
    }
    case "bstr":
        return Buffer.from(content, "hex")
    case "tstr":
        return content
    case "array":
        return content.map(native)
    case "map":
        if (new Set(content.map(([k]) => JSON.stringify(k))).size !== content.length)
            throw new Cannot("a Map holds each key once")
        return new Map(content.map(([k, v]) => [native(k), native(v)]))
    case "tag":
        return new cbor.Tagged(Number(content), native(value.value))
    case "undefined":
        return undefined
    case "simple":
        return new cbor.Simple(content)
    }
    throw new Cannot("no form for " + kind)
}

for (const c of JSON.parse(fs.readFileSync(process.argv[2], "utf8")).cases) {
    if (c.direction !== "read")
        continue
    try {
        console.log(c.name, encode(native(c.value)).toString("hex"))
    } catch (reason) {
        if (!(reason instanceof Cannot))
            throw reason
        console.log(c.name, "cannot", reason.message)
    }
}
