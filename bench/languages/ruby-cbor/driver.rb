# The driver of the Ruby gem cbor in the bench across languages: decode into the generic value of the language
# (Hash, Array, String, Integer), and encode of that value. A new String holds each output.
# usage: ruby driver.rb <message file> <warm-up milliseconds>
require "cbor"

COUNT_OF_SAMPLES = 7
NANOSECONDS_OF_A_SAMPLE = 50_000_000
TEXTS = %w[identity userid date request].freeze
message = File.binread(ARGV[0])
nanoseconds_of_warm_up = Integer(ARGV[1]) * 1_000_000

def now
  Process.clock_gettime(Process::CLOCK_MONOTONIC, :nanosecond)
end

value = CBOR.decode(message)
logs = value["logs"]
written = value.to_cbor
puts format("check records %d sum_of_sizes %d bytes_of_text %d encoded_bytes %d encode_equals_the_message %s",
            logs.size, logs.sum { |line| line["size"] }, logs.sum { |line| TEXTS.sum { |t| line[t].bytesize } },
            written.bytesize, written == message ? "yes" : "no")

print_the_samples = lambda do |row, one_pass|
  start = now
  one_pass.call while now - start < nanoseconds_of_warm_up
  COUNT_OF_SAMPLES.times do
    passes = 0
    start = at = now
    while at - start < NANOSECONDS_OF_A_SAMPLE
      one_pass.call
      passes += 1
      at = now
    end
    puts format("%s %.2f", row, (at - start).fdiv(passes).fdiv(logs.size))
  end
end

print_the_samples.call("decode", -> { CBOR.decode(message) })
print_the_samples.call("encode", -> { value.to_cbor })
