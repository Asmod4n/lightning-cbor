# Prints the result file of bench/function.sh as one table: a row per function, a column per build, B/A and A/A.
import json
import sys

d = json.load(open(sys.argv[1]))
builds = ["gxx", "clang"]
ms = 1e6


def ratio(summary):
    if not summary["pairs"]:
        return "no steady pair"
    interval = summary["interval"]
    return "%.3f (%s, %d pairs)" % (summary["median"], "%.3f to %.3f" % (interval["low"], interval["high"]) if interval else "no interval",
                                    summary["pairs"])


print("%s%s, %s -> %s, %d rounds, min_time %s, %d bytes per iteration" % (
    d["block"], " rows " + d["rows"] if d["rows"] else "", d["commit_a"]["id"][:10], d["commit_b"]["id"][:10], d["rounds"],
    d["min_time"], d["cold_bytes"]))
print("noise floor (max A/A deviation of the reliable cells): %.2f %%" % d["noise_floor"]["a_over_a_max_deviation_percent"])
print("cell: median of a in ms; B/A (interval, steady pairs); A/A (interval, steady pairs); [B/A, A/A over all pairs]")
print("* = %s" % d["difference_test"])
print("| function | " + " | ".join(builds) + " |")
print("|---" * (1 + len(builds)) + "|")
unreliable = []
for name in sorted({n for b in builds for n in d["cells"].get(b, {})}):
    cells = []
    for b in builds:
        r = d["cells"].get(b, {}).get(name)
        if r and "b_over_a_ratio" in r:
            if not r["reliable"]:
                unreliable.append("%s %s" % (name, b))
            cells.append("%.3f ms; %s%s; %s; [%.3f, %.3f]%s" % (
                r["a"]["median_ns"] / ms, ratio(r["b_over_a"]), "*" if r["difference_over_noise"] else "", ratio(r["a_over_a"]),
                r["b_over_a"]["median_of_all_pairs"], r["a_over_a"]["median_of_all_pairs"], "" if r["reliable"] else " NOT RELIABLE"))
        elif r:
            cells.append("; ".join(v + ": " + r[v]["error"].splitlines()[0] for v in ("a", "aa", "b") if "error" in r[v]) or "no steady pair")
        else:
            cells.append("no result")
    print("| %s | %s |" % (name, " | ".join(cells)))
if unreliable:
    print("not reliable on this machine, to be measured on other hardware: " + ", ".join(unreliable))
probe = d["memory_probe"]
print("memory probe of the steady pairs, median ns: " + ", ".join(
    "%s %s" % (b, "%.0f" % probe["median_ns_of_the_steady_pairs"][b] if probe["median_ns_of_the_steady_pairs"][b] else "none") for b in builds)
    + "; a ratio holds for this speed of the machine")
print(d["build"])
print("priority: %s" % d["priority"])
print("rounds kept %d, discarded %d" % (sum(r["kept"] for r in d["rounds_detail"]), sum(not r["kept"] for r in d["rounds_detail"])))
