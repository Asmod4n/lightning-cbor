#!/bin/bash
# The part of bench/function.sh that runs in the container: "build" makes the binaries, "measure" runs them and writes
# /run-dir/out/result.json.
set -eu
dir=/run-dir
# The highest level of the x86-64 psABI that the processor of this run has: x86-64-v4 where it has AVX-512 (F, BW,
# CD, DQ and VL), else x86-64-v3 (AVX2, BMI2, FMA). A processor below x86-64-v3 gets no bench.
level_of_this_processor() {
	local have feature
	have=" $(grep -m1 '^flags' /proc/cpuinfo) "
	for feature in avx2 bmi2 fma; do
		case "$have" in *" $feature "*) ;; *) echo "this processor has no $feature, so it is below x86-64-v3" >&2; exit 2 ;; esac
	done
	for feature in avx512f avx512bw avx512cd avx512dq avx512vl; do
		case "$have" in *" $feature "*) ;; *) echo x86-64-v3; return ;; esac
	done
	echo x86-64-v4
}
level=$(level_of_this_processor)
flags=${FLAGS:-"-std=c++26 -O2 -march=$level -falign-functions=64 -falign-loops=64 -fPIE -DNDEBUG -pipe"}
others="-isystem /others/glaze-v9.1.0/include -isystem /others/jsoncons-1.5.0/include -isystem /others/nlohmann-json-3.11.3/include -isystem /bench/generated"
link_flags="-pie -fuse-ld=mold"
libraries=${LIBRARIES:-}
compilers=${COMPILERS:-"gxx:g++-16 clang:clang++-23"}
variants="a aa b"
export GLIBC_TUNABLES=glibc.malloc.trim_threshold=1073741824:glibc.malloc.mmap_threshold=33554432:glibc.malloc.top_pad=268435456
. /bench/round.sh
. /cmake/warnings.sh

# g++ reads the members of a struct through reflection where it has it, as the tests do; clang has none.
flags_for() {
	case $1 in
	gxx) echo "$flags -freflection" ;;
	*) echo "$flags" ;;
	esac
}

pch_of() {
	local tag=$1 cc=$2 key header warnings
	warnings=$(warnings_for "$cc")
	key=$( { cat "$dir/std.hpp"; "$cc" --version; echo "$(flags_for "$tag") $warnings"; "$cc" -march=native -### -E -x c++ - < /dev/null 2>&1 | grep -oE '(-march=[a-z0-9_-]+|"-target-cpu" "[a-z0-9_-]+")'; } |
		sha256sum | cut -c1-16)
	header=/pch/$tag-$key/std.hpp
	if [ ! -e "$header.done" ]; then
		mkdir -p "/pch/$tag-$key"
		cp "$dir/std.hpp" "$header"
		case $tag in
		gxx) "$cc" $(flags_for "$tag") $warnings -x c++-header "$header" -o "$header.gch" ;;
		clang) "$cc" $(flags_for "$tag") $warnings -Xclang -fno-pch-timestamp -x c++-header "$header" -o "$header.pch" ;;
		esac
		touch "$header.done"
	fi
	case $tag in
	gxx) echo "-include $header -Winvalid-pch" ;;
	clang) echo "-Xclang -fno-pch-timestamp -include-pch $header.pch" ;;
	esac
}

compile() {
	local tag=$1 cc=$2 v=$3 pch=$4 src=$v flags_of_the_arm
	flags_of_the_arm=$(flags_for "$tag")
	[ "$v" = aa ] && src=a
	if [ "$v" = b ] && [ -n "${FLAGS_OF_B:-}" ]; then
		flags_of_the_arm="$(flags_for "$tag") $FLAGS_OF_B"
		pch=
	fi
	mkdir -p "$dir/bin" "$dir/log"
	if ccache "$cc" $flags_of_the_arm $(warnings_for "$cc") $pch -I"$dir/src/$src/include" $others -c "$dir/bench.cpp" -o "$dir/bin/$v.$tag.o" > "$dir/log/$v.$tag" 2>&1 &&
		"$cc" $flags_of_the_arm $link_flags "$dir/bin/$v.$tag.o" -lbenchmark -lpthread $libraries -o "$dir/bin/$v.$tag" >> "$dir/log/$v.$tag" 2>&1; then
		rm -f "${dir:?}/log/${v:?}.${tag:?}" "${dir:?}/bin/${v:?}.${tag:?}.o"
	else
		rm -f "${dir:?}/bin/${v:?}.${tag:?}" "${dir:?}/bin/${v:?}.${tag:?}.o"
	fi
}

build() {
	local start end tag cc pch
	start=$EPOCHREALTIME
	{ cat "$dir"/src/a/include/cbor/*.hpp "$dir"/src/b/include/cbor/*.hpp | grep -oE '^#include <[a-z_]+>' | sort -u
	  echo '#include <benchmark/benchmark.h>'; } > "$dir/std.hpp"
	for each in $compilers; do
		tag=${each%%:*}
		cc=${each#*:}
		pch=$(pch_of "$tag" "$cc")
		for v in $variants; do
			spawn compile "$tag" "$cc" "$v" "$pch"
		done
	done
	finish
	end=$EPOCHREALTIME
	python3 -I -c 'import sys; print("build: %.2f s for %s binaries" % (float(sys.argv[2]) - float(sys.argv[1]), sys.argv[3]))' \
		"$start" "$end" "$(ls "$dir/bin" | wc -l)" | tee "$dir/out/build"
	for f in "$dir"/log/*; do
		[ -e "$f" ] || continue
		echo "did not compile: $(basename "$f")"
		head -n "$error_lines_shown" "$f"
	done
}

one_round() {
	local try=$1 attempt=$2 tags arms tag arm filter=
	[ -z "${ROWS:-}" ] || filter="--benchmark_filter=memory_probe|$ROWS"
	if [ $((attempt % 2)) -eq 0 ]; then tags="gxx clang"; else tags="clang gxx"; fi
	if [ $((attempt / 2 % 2)) -eq 0 ]; then arms="aa a b"; else arms="b a aa"; fi
	for tag in $tags; do
		for arm in $arms; do
			[ -x "$dir/bin/$arm.$tag" ] || continue
			$runner "$dir/bin/$arm.$tag" --benchmark_min_time="$MIN_TIME" $filter --benchmark_out_format=json \
				--benchmark_enable_random_interleaving="${ROWS_IN_RANDOM_ORDER:-false}" \
				--benchmark_out="$try/$arm.$tag.json" < /dev/null > /dev/null 2>> "$dir/out/err.txt" ||
				echo "$arm.$tag" >> "$dir/out/failed.txt"
		done
	done
}

each_pair_has_enough_steady_starts() {
	python3 -I /bench/pairs.py enough "$dir/out" "$STEADY_PAIRS" $binaries
}

measure() {
	runner=$(ask_priority "$dir/out")
	echo "priority: $(cat "$dir/out/priority")"
	binaries=$(cd "$dir/bin" && ls)
	run_rounds "$ROUNDS" "$dir/out" one_round each_pair_has_enough_steady_starts "$ROUND_SECONDS"
	export EVENTS_OF_THE_MACHINE_PROBE=$events_of_the_machine_probe COMPILERS_USED=$compilers
	python3 -I /bench/context.py "$dir" "$steal_limit_percent" g++-16 clang++-23 -- "$dir/bin/a.gxx" "$dir/bin/a.clang" \
		> "$dir/out/context.json"
	python3 -I - "$dir" "$flags" "$(warnings_for g++-16 | tr '\n' ' ')" "$(warnings_for clang++-23 | tr '\n' ' ')" \
		> "$dir/out/result.json" <<'PY'
import json, os, statistics, sys

sys.path.insert(0, "/bench")
import pairs

d, flags, warnings_gxx, warnings_clang = sys.argv[1:5]
env = os.environ
machine_floor = float(env["NOISE_FLOOR_PERCENT"]) / 100
needed_pairs = int(env["STEADY_PAIRS"])


def read(path):
    return open(path).read().strip() if os.path.exists(path) else ""


rounds = pairs.rounds_of(os.path.join(d, "out"))
error_text_bytes = 2000
errors = {f: read(os.path.join(d, "log", f))[:error_text_bytes] for f in os.listdir(os.path.join(d, "log"))} if os.path.isdir(os.path.join(d, "log")) else {}
tags = ("gxx", "clang")
arms = ("a", "aa", "b")
functions = sorted({name for r in rounds.values() for t in r.values() for start in t.values() for name in start} - set(pairs.probes))


def ratios_of(tag, name, arm, steady_only):
    found = []
    for number in sorted(rounds):
        starts = rounds[number].get(tag, {})
        if "a" in starts and arm in starts and name in starts["a"] and name in starts[arm]:
            if not steady_only or pairs.is_steady(starts["a"], starts[arm]):
                found.append(starts[arm][name] / starts["a"][name])
    return found


def outside_one(summary):
    return summary["interval"] is not None and not summary["interval"]["low"] <= 1 <= summary["interval"]["high"]


cells = {}
for tag in tags:
    for name in functions or ["(none)"]:
        row = {}
        for arm in arms:
            times = [rounds[n][tag][arm][name] for n in sorted(rounds) if name in rounds[n].get(tag, {}).get(arm, {})]
            if times:
                row[arm] = {"repetitions_ns": times, "median_ns": statistics.median(times), "spread": max(times) / min(times) - 1}
            else:
                row[arm] = {"error": errors.get(f"{arm}.{tag}", "no result")}
        for arm, key in (("aa", "a_over_a"), ("b", "b_over_a")):
            row[key] = dict(pairs.summary_of(ratios_of(tag, name, arm, True)),
                            median_of_all_pairs=pairs.summary_of(ratios_of(tag, name, arm, False))["median"],
                            all_pairs=len(ratios_of(tag, name, arm, False)))
        control, change = row["a_over_a"], row["b_over_a"]
        if control["pairs"] and change["pairs"]:
            row["a_over_a_ratio"], row["b_over_a_ratio"] = control["median"], change["median"]
            control_failed = outside_one(control) and abs(control["median"] - 1) > machine_floor
            row["reliable"] = min(control["pairs"], change["pairs"]) >= needed_pairs and not control_failed
            row["difference_over_noise"] = (row["reliable"] and outside_one(change) and
                                            abs(change["median"] - 1) > max(abs(control["median"] - 1), machine_floor))
        cells.setdefault(tag, {})[name] = row

starts = [{"round": n, "tag": tag, "arm": arm, **{p: rounds[n][tag][arm].get(p) for p in pairs.probes}}
          for n in sorted(rounds) for tag in sorted(rounds[n]) for arm in sorted(rounds[n][tag])]
steady = {tag: {arm: [n for n in sorted(rounds) if "a" in rounds[n].get(tag, {}) and arm in rounds[n][tag] and
                      pairs.is_steady(rounds[n][tag]["a"], rounds[n][tag][arm])] for arm in ("aa", "b")} for tag in tags}
levels = {tag: [rounds[n][tag]["a"]["memory_probe_before"] for arm in steady[tag] for n in steady[tag][arm]] for tag in tags}
probes = [line.split() for line in open(os.path.join(d, "out", "probes"))]
seconds_of_the_probes = [float(seconds) for _, seconds in probes if seconds != "failed"]
context = json.load(open(os.path.join(d, "out", "context.json")))
binaries = context.pop("binaries")
aa_dev = [abs(r["a_over_a_ratio"] - 1) for c in cells.values() for r in c.values() if r.get("reliable")]
print(json.dumps({
    "time": env["STAMP"],
    "block": env["BLOCK"],
    "what": "each function of bench/function/%s.cpp over a buffer of COLD_BYTES bytes of items; a = commit a, aa = commit a built again, b = commit b; a ratio is the median over the pairs of starts of one round whose memory probes lie within %g %%" % (env["BLOCK"], 100 * pairs.steady_limit),
    "rows": env.get("ROWS", ""),
    "commit_a": {"given": env["COMMIT_A"], "id": read(os.path.join(d, "src", "a", "id"))},
    "commit_b": {"given": env["COMMIT_B"], "id": read(os.path.join(d, "src", "b", "id"))},
    "bench_sources_commit": env["BENCH_COMMIT"],
    "image": env["IMAGE"],
    "flags": flags,
    "flags_added_for_gxx": "-freflection",
    "flags_added_for_b": env.get("FLAGS_OF_B", ""),
    "compilers": env["COMPILERS_USED"],
    "warnings": {"gxx": warnings_gxx.strip(), "clang": warnings_clang.strip()},
    "link_flags": env.get("LINK_FLAGS_USED", "-pie -fuse-ld=mold"),
    "gxx_binary": binaries.get("a.gxx", {}),
    "clang_binary": binaries.get("a.clang", {}),
    "rounds": len(rounds),
    "rounds_limit": int(env["ROUNDS"]),
    "round_seconds_limit": int(env["ROUND_SECONDS"]),
    "steady_pairs_needed": needed_pairs,
    "min_time": env["MIN_TIME"],
    "cold_bytes": int(env["COLD_BYTES"]),
    "build": read(os.path.join(d, "out", "build")),
    **context,
    "machine_probe": {
        "what": "seconds that sysbench cpu takes for %s events on one thread, before the first round and after the last round of the run" % env["EVENTS_OF_THE_MACHINE_PROBE"],
        "after_rounds_tried": [int(after) for after, _ in probes],
        "seconds": [None if seconds == "failed" else float(seconds) for _, seconds in probes],
        "least_seconds": min(seconds_of_the_probes, default=None),
        "greatest_seconds": max(seconds_of_the_probes, default=None),
    },
    "memory_probe": {
        "what": "ns of one read pass over COLD_BYTES bytes, as the first and the last row of each start; a pair of starts is steady when its four probes lie within %g %% (greatest over least)" % (100 * pairs.steady_limit),
        "steady_rounds": steady,
        "median_ns_of_the_steady_pairs": {tag: statistics.median(levels[tag]) if levels[tag] else None for tag in tags},
        "least_ns_of_the_steady_pairs": {tag: min(levels[tag], default=None) for tag in tags},
        "greatest_ns_of_the_steady_pairs": {tag: max(levels[tag], default=None) for tag in tags},
        "starts": starts,
    },
    "noise_floor": {"a_over_a_max_deviation_percent": 100 * max(aa_dev, default=0)},
    "difference_test": "B differs from A when the cell has at least %d steady pairs for A/A and for B/A, the interval of A/A holds 1 or A/A lies within the floor, the interval of B/A does not hold 1, and B/A lies further from 1 than A/A and than the floor of %s %%; an interval is the distribution-free interval of the median from the order statistics, coverage at least %g %%" % (needed_pairs, env["NOISE_FLOOR_PERCENT"], 100 * pairs.confidence),
    "cells": cells,
}, indent=1))
PY
}

"$1"
