#!/bin/bash
# usage: test/run.sh [<compiler> <standard>]
# Compiles the library and its tests in podman, all files at the same time, and runs the program. Most tests are
# static_asserts, so they passed when the files compile. The compiler is g++-16 with C++26 when none is named. TEST_IMAGE names the image.
# clang++ compiles with no exceptions and g++ with them, because the library works in both builds.
# A run that passes leaves a stamp for the files as they stood at its start; the guard before a push to dev looks
# for that stamp.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repo=$(dirname "$here")
stamp=$(python3 "$repo/.claude/hooks/key_of_the_tested_files.py")
podman run --rm --network none -v "$repo":/w:ro,z -w /w "localhost/${TEST_IMAGE:-compiler}" bash -c '
set -eu
mapfile -t flags < cmake/warnings-always.txt
case $1 in
clang*) mapfile -t -O ${#flags[@]} flags < <(cat cmake/warnings-clang.txt cmake/limits-of-a-constant-clang.txt) ;;
*) mapfile -t -O ${#flags[@]} flags < cmake/limits-of-a-constant-gcc.txt ;;
esac
case $1 in clang*) flags+=(-fno-exceptions) ;; esac
[ "$1 $2" != "g++-16 26" ] || flags+=(-freflection)
start=$EPOCHSECONDS
mkdir /tmp/objects
printf "%s\n" test/test.cpp test/declarations.cpp src/edn.cpp src/edn_at_path.cpp src/edn_stream_parser.cpp src/ip.cpp src/parse_edn.cpp | xargs -P "$(nproc)" -I{} bash -c '\''
	source=$1
	shift
	exec "$@" -c "$source" -o "/tmp/objects/$(basename "$source").o"'\'' one {} \
	"$1" "-std=c++$2" "${flags[@]}" -DCBOR_HAS_SIMDUTF -Iinclude -isystem third_party/pfr/include
"$1" /tmp/objects/*.o -lsimdutf -o /tmp/cbor_test
/tmp/cbor_test
echo "$1, C++$2: the tests passed, $((EPOCHSECONDS - start)) s"' run "${1:-g++-16}" "${2:-26}"
mkdir -p "$(dirname "$stamp")"
touch "$stamp"
