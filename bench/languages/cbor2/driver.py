# The driver of agronholm/cbor2 (Python) in the bench across languages: decode into the generic value of the
# language (dict, list, str, int), and encode of that value. A new bytes object holds each output.
# usage: python3 -I driver.py <message file> <warm-up milliseconds>
import sys, time
import cbor2

count_of_samples = 7
nanoseconds_of_a_sample = 50_000_000
texts = ("identity", "userid", "date", "request")
message = open(sys.argv[1], "rb").read()
nanoseconds_of_warm_up = int(sys.argv[2]) * 1_000_000

value = cbor2.loads(message)
logs = value["logs"]
written = cbor2.dumps(value)
print("check records %d sum_of_sizes %d bytes_of_text %d encoded_bytes %d encode_equals_the_message %s" % (
    len(logs), sum(line["size"] for line in logs), sum(len(line[t].encode()) for line in logs for t in texts),
    len(written), "yes" if written == message else "no"))


def print_the_samples(row, one_pass):
    start = time.perf_counter_ns()
    while time.perf_counter_ns() - start < nanoseconds_of_warm_up:
        one_pass()
    for _ in range(count_of_samples):
        passes = 0
        start = now = time.perf_counter_ns()
        while now - start < nanoseconds_of_a_sample:
            one_pass()
            passes += 1
            now = time.perf_counter_ns()
        print("%s %.2f" % (row, (now - start) / passes / len(logs)))


print_the_samples("decode", lambda: cbor2.loads(message))
print_the_samples("encode", lambda: cbor2.dumps(value))
