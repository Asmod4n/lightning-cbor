# The pairs of a function bench: the ratios of the starts of one round, and the interval of their median.
# usage: pairs.py enough <out dir> <least pairs> (exit status 0 when each row that ran in two arms has a narrow
# interval against arm a)
import glob
import json
import math
import os
import statistics
import sys

narrow_limit = 0.03
confidence = 0.95
rounds_until_the_orders_repeat = 4
arms_against_a = ("aa", "b")
units_in_ns = {"ns": 1, "us": 1e3, "ms": 1e6, "s": 1e9}


def rows_of_a_start(path):
    return {b["name"]: b["real_time"] * units_in_ns[b["time_unit"]] for b in json.load(open(path))["benchmarks"]
            if not b.get("error_occurred")}


def rounds_of(out):
    rounds = {}
    for path in glob.glob(os.path.join(out, "round*", "*.json")):
        arm, tag = os.path.basename(path)[:-5].split(".")
        number = int(os.path.basename(os.path.dirname(path))[len("round"):])
        rounds.setdefault(number, {}).setdefault(tag, {})[arm] = rows_of_a_start(path)
    return rounds


def ratios_of(rounds, tag, row, arm):
    starts = [rounds[number].get(tag, {}) for number in sorted(rounds)]
    return [start[arm][row] / start["a"][row] for start in starts if row in start.get("a", {}) and row in start.get(arm, {})]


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


def is_narrow(summary, least_pairs):
    interval = summary["interval"]
    return (interval is not None and summary["pairs"] >= least_pairs and
            (interval["high"] - interval["low"]) / summary["median"] <= narrow_limit)


def each_row_is_narrow(rounds, least_pairs):
    ran = {(tag, arm, row) for r in rounds.values() for tag, arms in r.items() for arm, rows in arms.items() for row in rows}
    wanted = [(tag, row, arm) for tag, arm, row in ran if arm in arms_against_a and (tag, "a", row) in ran]
    return bool(wanted) and all(is_narrow(summary_of(ratios_of(rounds, *each)), least_pairs) for each in wanted)


if __name__ == "__main__":
    if len(sys.argv) != 4 or sys.argv[1] != "enough":
        sys.exit("usage: pairs.py enough <out dir> <least pairs>")
    count_of_rounds = len(glob.glob(os.path.join(sys.argv[2], "round*[0-9]")))
    if count_of_rounds % rounds_until_the_orders_repeat != 0:
        sys.exit(1)
    sys.exit(0 if each_row_is_narrow(rounds_of(sys.argv[2]), int(sys.argv[3])) else 1)
