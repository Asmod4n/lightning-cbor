#!/bin/bash
# Runs in the container: builds each block of the bench for both compilers and counts the lines of code that run.
set -eu
cd /l
python3 -I foreign.py > bin/foreign.S
gcc-16 -c bin/foreign.S -o bin/foreign.o
one() {
	local block=$1 tag=$2
	shift 2
	"$@" -O2 -march=x86-64-v3 -falign-functions=64 -falign-loops=64 -fPIE -DNDEBUG -Ishim -I/w/include \
		-I/w/bench/function "/w/bench/function/$block.cpp" bin/foreign.o -pie -fuse-ld=mold -Wl,-z,now -o "bin/$block.$tag"
	MODE=count COLD_BYTES=32768 valgrind --tool=callgrind --collect-atstart=no --dump-instr=yes --compress-strings=no \
		--compress-pos=no --callgrind-out-file="/l/out/$block.$tag.cg" "bin/$block.$tag" \
		> "out/$block.$tag.ops" 2> "out/$block.$tag.err"
}
export -f one
for b in minecraft_savedata twitter schema_sequences typical_messages maps schema typed_arrays structs_numbers structs_known; do
	echo "$b gxx g++-16 -std=c++26 -freflection"
	echo "$b clang clang++-23 -std=c++26"
done | xargs -P 4 -L 1 bash -c 'one "$@" || echo "failed: $1 $2"' _
python3 -I lines.py minecraft_savedata,twitter,schema_sequences,typical_messages,maps,schema,typed_arrays,structs_numbers,structs_known
