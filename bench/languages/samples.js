// The part that the two JavaScript drivers share: the check line and the samples of one row.
"use strict"
const COUNT_OF_SAMPLES = 7
const NANOSECONDS_OF_A_SAMPLE = 50_000_000n
const TEXTS = ["identity", "userid", "date", "request"]

exports.print_the_check = (logs, written, message) => {
    const sum_of_sizes = logs.reduce((sum, line) => sum + BigInt(line.size), 0n)
    const bytes_of_text = logs.reduce((sum, line) => sum + TEXTS.reduce((s, t) => s + Buffer.byteLength(line[t]), 0), 0)
    console.log(`check records ${logs.length} sum_of_sizes ${sum_of_sizes} bytes_of_text ${bytes_of_text} ` +
                `encoded_bytes ${written.length} encode_equals_the_message ${Buffer.compare(written, message) === 0 ? "yes" : "no"}`)
}

exports.print_the_samples = (row, warm_up_milliseconds, records, one_pass) => {
    const nanoseconds_of_warm_up = BigInt(warm_up_milliseconds) * 1_000_000n
    for (const start = process.hrtime.bigint(); process.hrtime.bigint() - start < nanoseconds_of_warm_up;)
        one_pass()
    for (let sample = 0; sample < COUNT_OF_SAMPLES; ++sample) {
        let passes = 0
        const start = process.hrtime.bigint()
        let now = start
        while (now - start < NANOSECONDS_OF_A_SAMPLE) {
            one_pass()
            ++passes
            now = process.hrtime.bigint()
        }
        console.log(`${row} ${(Number(now - start) / passes / records).toFixed(2)}`)
    }
}
