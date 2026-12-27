#!/bin/bash
# usage: bench/function.sh <commit-a> <commit-b> <block>
# Measures the functions of bench/function/<block>.cpp for two commits with g++ and clang++ in podman.
# The method stands in the state of the repository, topic bench. OTHERS_DIR names a directory with the
# libraries that a block compares against; it is mounted at /others. FLAGS_OF_B names build flags that only
# commit b gets, after the flags of both. LIBRARIES names the libraries that a block links, as flags of the linker. ROWS names the rows that run, as a regular expression of Google
# Benchmark; with no ROWS every row of the block runs. COMPILERS names the compilers as tag:compiler pairs, for
# example "gxx:g++-16"; with no COMPILERS both g++ and clang++ build. A run ends when each pair of arms has STEADY_PAIRS pairs
# of starts at one speed of the machine, after ROUND_SECONDS, or after ROUNDS rounds. ROWS_IN_RANDOM_ORDER=true gives
# the rows of each start a new order, for a table that compares the rows of one block (bench/rows.py).
set -eu
[ $# -eq 3 ] || { echo "usage: $0 <commit-a> <commit-b> <block>" >&2; exit 2; }
commit_a=$1
commit_b=$2
block=$3
here=$(cd "$(dirname "$0")" && pwd)
repo=$(dirname "$here")
source_file=bench/function/$block.cpp
[ -f "$repo/$source_file" ] || { echo "no file $source_file" >&2; exit 2; }
root=${CBOR_BUILD_ROOT:-/home/user/lightning-cbor-build}
cache=${CCACHE_HOST_DIR:-/home/user/.ccache}
image=${BENCH_IMAGE:-compiler}
RESULTS_DIR=${RESULTS_DIR:-$here/results}
ROUNDS=${ROUNDS:-60}
ROUND_SECONDS=${ROUND_SECONDS:-180}
STEADY_PAIRS=${STEADY_PAIRS:-6}
MIN_TIME=${MIN_TIME:-0.05s}
level_one_data=$(cat /sys/devices/system/cpu/cpu0/cache/index0/size)
[ "$(cat /sys/devices/system/cpu/cpu0/cache/index0/type)" = Data ] || { echo "cache index0 is not the level 1 data cache" >&2; exit 2; }
COLD_BYTES=${COLD_BYTES:-$((${level_one_data%K} * 1024 / 2))}
NOISE_FLOOR_PERCENT=${NOISE_FLOOR_PERCENT:-3}
GATE_SECONDS=${GATE_SECONDS:-2}

for tool in podman git flock vmstat ps python3 tar; do
	command -v "$tool" > /dev/null || { echo "missing tool: $tool" >&2; exit 2; }
done
. "$here/gate.sh"
. "$here/host.sh"

mkdir -p "$root" "$cache" "$root/function/pch" "$RESULTS_DIR"
take_run_lock "$root"

stamp=$(date -u +%Y-%m-%d-%H%M%SZ)
run=$root/function/$stamp
mkdir -p "$run/src/a" "$run/src/b" "$run/out"
trap 'rm -rf "${run:?}"' EXIT
for v in a b; do
	c=commit_$v
	git -C "$repo" archive "${!c}" include | tar -x -C "$run/src/$v"
	git -C "$repo" rev-parse --verify "${!c}^{commit}" > "$run/src/$v/id"
done
cp "$repo/$source_file" "$run/bench.cpp"
cp "$repo/bench/function/memory_probe.hpp" "$run/memory_probe.hpp"
bench_commit=$(name_bench_commit "$repo" "$source_file" bench/function.sh bench/function-run.sh bench/gate.sh bench/host.sh \
	bench/round.sh bench/context.py bench/pairs.py bench/function/memory_probe.hpp cmake)

build_and_measure_in_container "$image" "$run" function-run.sh \
	-v "$cache":/ccache:U -v "$root/function/pch":/pch:U \
	-e CCACHE_DIR=/ccache -e CCACHE_SLOPPINESS=pch_defines,time_macros,include_file_mtime,include_file_ctime \
	-e ROUNDS="$ROUNDS" -e ROUND_SECONDS="$ROUND_SECONDS" -e STEADY_PAIRS="$STEADY_PAIRS" -e ROWS="${ROWS:-}" -e MIN_TIME="$MIN_TIME" -e COLD_BYTES="$COLD_BYTES" -e FLAGS="${FLAGS:-}" -e FLAGS_OF_B="${FLAGS_OF_B:-}" -e LIBRARIES="${LIBRARIES:-}" -e COMPILERS="${COMPILERS:-}" \
	-e NOISE_FLOOR_PERCENT="$NOISE_FLOOR_PERCENT" -e BLOCK="$block" -e STAMP="$stamp" -e COMMIT_A="$commit_a" \
	-e COMMIT_B="$commit_b" -e BENCH_COMMIT="$bench_commit" -e ROWS_IN_RANDOM_ORDER="${ROWS_IN_RANDOM_ORDER:-false}" -v "${OTHERS_DIR:-/home/user/others}":/others:ro

cp "$run/out/result.json" "$RESULTS_DIR/function-$block-$stamp.json"
echo "wrote $RESULTS_DIR/function-$block-$stamp.json"
python3 -I "$here/function-table.py" "$RESULTS_DIR/function-$block-$stamp.json"
