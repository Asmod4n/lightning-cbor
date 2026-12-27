# Compares the rows of one run with each other: usage: rows.py <result file> <row that is 1> [row...]
# The run measures one commit against itself with ROWS_IN_RANDOM_ORDER=true, so its three arms are the same code. A ratio
# is the time of a row over the time of the first row in the same start, and the table gives the median of all starts
# with its interval. The noise is the greatest difference between the medians of the three arms.
import json
import os
import statistics
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pairs


def ratios(cells, row, base, arm):
    return [t / b for t, b in zip(cells[row][arm]["repetitions_ns"], cells[base][arm]["repetitions_ns"], strict=True)]


def table(result, base, rows):
    found = {}
    for tag, cells in result["cells"].items():
        if "median_ns" not in cells.get(base, {}).get("a", {}):
            continue
        for row in rows or cells:
            if "median_ns" not in cells.get(row, {}).get("a", {}):
                continue
            of_the_arm = [ratios(cells, row, base, arm) for arm in ("a", "aa", "b")]
            medians = [statistics.median(r) for r in of_the_arm]
            whole = pairs.summary_of([r for arm in of_the_arm for r in arm])
            found.setdefault(tag, {})[row] = {
                "ratio": whole["median"], "low": whole["interval"]["low"], "high": whole["interval"]["high"],
                "starts": whole["pairs"], "noise_percent": 100 * (max(medians) / min(medians) - 1)}
    return found


if __name__ == "__main__":
    result = json.load(open(sys.argv[1]))
    if result["commit_a"]["id"] != result["commit_b"]["id"] or result["flags_added_for_b"]:
        sys.exit("the arms of this run are not the same code")
    for tag, rows in table(result, sys.argv[2], sys.argv[3:]).items():
        print(tag)
        for row, r in sorted(rows.items(), key=lambda each: each[1]["ratio"]):
            print(f'{row:36} {r["ratio"]:7.3f}  {r["low"]:.3f} to {r["high"]:.3f}  {r["starts"]} starts  noise {r["noise_percent"]:.1f} %')
