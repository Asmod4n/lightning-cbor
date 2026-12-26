#!/bin/bash
# Runs in the container: times each operation alone, with foreign code between the operations. The unit is the tick
# of the time stamp counter; an empty operation is subtracted.
set -eu
cd /l
blocks="typical_messages schema maps"
one() {
	local block=$1 tag=$2
	shift 2
	"$@" -O2 -march=x86-64-v3 -falign-functions=64 -falign-loops=64 -fPIE -DNDEBUG -Ishim -I/w/include \
		-I/w/bench/function "/w/bench/function/$block.cpp" bin/foreign.o -pie -fuse-ld=mold -Wl,-z,now -o "bin/$block.$tag.time"
}
export -f one
for b in $blocks; do
	echo "$b gxx g++-16 -std=c++26 -freflection"
	echo "$b clang clang++-23 -std=c++26"
done | xargs -P 4 -L 1 bash -c 'one "$@" || echo "failed: $1 $2"' _
grep -m1 "MHz" /proc/cpuinfo
for block in $blocks; do
	for tag in gxx clang; do
		[ -x "bin/$block.$tag.time" ] && MODE=time REPETITIONS=30 COLD_BYTES=16384 "bin/$block.$tag.time" > "out/$block.$tag.time"
	done
done
python3 -I - $blocks <<'PY'
import collections, statistics, sys
sizes = ("4again", "8", "12", "16", "24", "48")
print(f'{"ratio of the time to the time with 4 KiB of foreign code":62}', *(f'{s:>6}' for s in sizes), '  ticks at 4, extra ticks at 48')
for block in sys.argv[1:]:
    for tag in ("gxx", "clang"):
        t = collections.defaultdict(list)
        for line in open(f"/l/out/{block}.{tag}.time"):
            name, size, ticks = line.split()
            t[name, size].append(float(ticks))
        m = {k: statistics.median(v) for k, v in t.items()}
        empty = m["foreign_alone", "4"]
        for name in dict.fromkeys(n for n, _ in t):
            if name == "foreign_alone":
                print(f"{block} {tag} empty operation: {empty:.0f} ticks, at 48 KiB {m[name, '48']:.0f}")
                continue
            base = m[name, "4"] - empty
            print(f"{block + ' ' + tag + ' ' + name:62}", *(f"{(m[name, s] - empty) / base:6.2f}" for s in sizes), f'{base:10.0f} {m[name, "48"] - m[name, "4"]:8.0f}')
PY
