#!/bin/bash
# Usage: test/safe_cxx.sh [test file...]   (default: every test/*.cpp)
# Checks the library with Safe C++ at compile time, in podman: each named test file is compiled with -fsafe-cxx and
# -fsyntax-only, and serves as the instantiations of the library. Nothing is built and nothing runs. Only a
# diagnostic in include/cbor counts; one in a test file, in doctest or in a header of a third party does not.
# It prints each refused line of the library once, with its reason and the count, and exits 1 when there is one.
set -uo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
files=("$@")
[ ${#files[@]} -gt 0 ] || files=($(cd "$repo" && ls test/*.cpp))
podman run --rm -v "$repo":/w:ro,Z -w /w localhost/compiler bash -c '
for f in "$@"; do
  /opt/safe-c/bin/clang++ -fsafe-cxx -stdlib=libc++ -std=c++26 -fsyntax-only -ferror-limit=0 \
    -Iinclude -isystem third_party/simdutf/include -Itest "$f" 2>&1
done | grep -E "^include/cbor/[^:]+:[0-9]+:[0-9]+: (error|warning)" | sort -u -t: -k1,2 > /tmp/refused.txt
cat /tmp/refused.txt | cut -c1-300
count=$(wc -l < /tmp/refused.txt)
echo "safe-cxx: $count refused lines of include/cbor"
[ "$count" -eq 0 ]
' check "${files[@]}"
