// Reads lines "name hex" and prints "name <the value that cbor-x decoded, in the neutral form>" or "name error <text>".
// The options of the decoder stand in partner.json with their reasons.
import fs from "node:fs"
import { Decoder, Tag } from "/opt/cbor-x/node-index.js"

const STDIN = 0
const decoder = new Decoder({useRecords: false, mapsAsObjects: false})

function bits_of_a_double(number) {
    const bytes = Buffer.alloc(Float64Array.BYTES_PER_ELEMENT)
    bytes.writeDoubleBE(number)
    return bytes.toString("hex")
}

function neutral(value) {
    if (value === null || typeof value === "boolean")
        return value
    if (value === undefined)
        return {undefined: true}
    if (typeof value === "bigint")
        return {int: value.toString()}
    // A JavaScript number does not say whether the item was an integer or a float.
    if (typeof value === "number") {
        const is_an_integer = Number.isInteger(value) && !Object.is(value, -0)
        return is_an_integer ? {int: value.toString()} : {float: bits_of_a_double(value)}
    }
    if (typeof value === "string")
        return {tstr: value}
    if (Buffer.isBuffer(value))
        return {bstr: value.toString("hex")}
    if (Array.isArray(value))
        return {array: value.map(neutral)}
    if (value instanceof Map)
        return {map: Array.from(value, ([k, v]) => [neutral(k), neutral(v)])}
    if (value instanceof Tag)
        return {tag: value.tag.toString(), value: neutral(value.value)}
    if (value instanceof Date)
        return {time: (value.getTime() / 1000).toString()}
    if (value instanceof Set)
        return {set: Array.from(value, neutral)}
    if (ArrayBuffer.isView(value))
        return {typed_array: value.constructor.name, elements: Array.from(value, (e) => e.toString())}
    if (Object.getPrototypeOf(value) === Object.prototype)
        return {map: Object.entries(value).map(([k, v]) => [neutral(k), neutral(v)])}
    return {unknown: String(value)}
}

for (const line of fs.readFileSync(STDIN, "utf8").split("\n")) {
    const [name, item] = line.split(" ")
    if (item === undefined)
        continue
    try {
        console.log(name, JSON.stringify(neutral(decoder.decode(Buffer.from(item, "hex")))))
    } catch (error) {
        console.log(name, "error", String(error))
    }
}
