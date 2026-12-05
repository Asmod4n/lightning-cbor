// Writes each case of direction "read" with cbor-x: "name hex", or "name cannot <reason>".
// The options of the encoder stand in partner.json with their reasons.
import fs from "node:fs"
import { Encoder, Tag } from "/opt/cbor-x/node-index.js"

const encoder = new Encoder({useRecords: false, useTag259ForMaps: false})
// The decoder of cbor-x gives a BigInt for an integer of more than 32 bits, so the driver gives the encoder one.
const LEAST_INTEGER_AS_A_NUMBER = -(2n ** 32n)
const INTEGERS_AS_A_NUMBER_END = 2n ** 32n
const MAJOR_TYPE_OF_A_FLOAT = 7
const BITS_UNDER_THE_MAJOR_TYPE = 5
const READ_A_FLOAT = {float16: "getFloat16", float32: "getFloat32", float64: "getFloat64"}

class Cannot extends Error {}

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
        const is_a_number = LEAST_INTEGER_AS_A_NUMBER <= integer && integer < INTEGERS_AS_A_NUMBER_END
        return is_a_number ? Number(integer) : integer
    }
    case "float16":
    case "float32":
    case "float64": {
        const number = float_of_bits(kind, content)
        if (encoder.encode(number)[0] >> BITS_UNDER_THE_MAJOR_TYPE !== MAJOR_TYPE_OF_A_FLOAT)
            throw new Cannot("the encoder writes a number with no fraction as an integer")
        return number
    }
    case "bstr":
        return Buffer.from(content, "hex")
    case "tstr":
        return content
    case "array":
        return content.map(native)
    case "map": {
        if (new Set(content.map(([k]) => JSON.stringify(k))).size !== content.length)
            throw new Cannot("an object and a Map hold each key once")
        const pairs = content.map(([k, v]) => [native(k), native(v)])
        // An object is the form that the README gives for a map. Its keys are strings, so another key needs a Map.
        return pairs.every(([k]) => typeof k === "string") ? Object.fromEntries(pairs) : new Map(pairs)
    }
    case "tag":
        return new Tag(native(value.value), Number(content))
    case "undefined":
        return undefined
    }
    throw new Cannot("no form for " + kind)
}

for (const c of JSON.parse(fs.readFileSync(process.argv[2], "utf8")).cases) {
    if (c.direction !== "read")
        continue
    try {
        console.log(c.name, Buffer.from(encoder.encode(native(c.value))).toString("hex"))
    } catch (reason) {
        if (!(reason instanceof Cannot))
            throw reason
        console.log(c.name, "cannot", reason.message)
    }
}
