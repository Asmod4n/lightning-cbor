# The pairs of a function bench: which starts ran at one speed of the machine, and the interval of a median.
# usage: pairs.py enough <out dir> <needed pairs> <binary>... (exit status 0 when each pair of arms of each
# compiler has the needed count of steady pairs)
import glob
import json
import math
import os
import statistics
import sys

steady_limit = 0.05
confidence = 0.95
probes = ("memory_probe_before", "memory_probe_after")
units_in_ns = {"ns": 1, "us": 1e3, "ms": 1e6, "s": 1e9}


def rows_of_a_start(path):
    return {b["name"]: b["real_time"] * units_in_ns[b["time_unit"]] for b in json.load(open(path))["benchmarks"]
            if not b.get("error_occurred")}


def is_steady(*starts):
    times = [start.get(probe) for start in starts for probe in probes]
    return None not in times and max(times) / min(times) - 1 <= steady_limit


def rounds_of(out):
    rounds = {}
    for path in glob.glob(os.path.join(out, "round*", "*.json")):
        arm, tag = os.path.basename(path)[:-5].split(".")
        number = int(os.path.basename(os.path.dirname(path))[len("round"):])
        rounds.setdefault(number, {}).setdefault(tag, {})[arm] = rows_of_a_start(path)
    return rounds


def count_of_steady_pairs(rounds, tag, arm):
    return sum(1 for r in rounds.values() if "a" in r.get(tag, {}) and arm in r[tag] and is_steady(r[tag]["a"], r[tag][arm]))


def interval_of_the_median(values):
    ordered = sorted(values)
    n = len(ordered)
    rank, below = 0, 0.0
    while rank < n // 2 and below + math.comb(n, rank) / 2 ** n <= (1 - confidence) / 2:
        below += math.comb(n, rank) / 2 ** n
        rank += 1
    if rank == 0:
        return None
    return {"low": ordered[rank - 1], "high": ordered[n - rank], "coverage": 1 - 2 * below}


def summary_of(ratios):
    return {"pairs": len(ratios), "median": statistics.median(ratios) if ratios else None,
            "interval": interval_of_the_median(ratios) if ratios else None}


if __name__ == "__main__":
    if sys.argv[1] != "enough":
        sys.exit("usage: pairs.py enough <out dir> <needed pairs> <binary>...")
    rounds = rounds_of(sys.argv[2])
    binaries = [b.split(".") for b in sys.argv[4:]]
    tags = {tag for _, tag in binaries}
    wanted = [(tag, arm) for arm, tag in binaries if arm != "a" and ["a", tag] in binaries]
    sys.exit(0 if wanted and all(count_of_steady_pairs(rounds, tag, arm) >= int(sys.argv[3]) for tag, arm in wanted) else 1)
