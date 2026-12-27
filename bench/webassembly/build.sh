#!/bin/bash
# usage: bench/webassembly/build.sh <commit-a> <commit-b> <directory>
# Builds bench/webassembly/kernel.cpp for two commits as WebAssembly with clang++-23 and writes
# <directory>/index.html: one page that holds both modules and measures them in a browser.
# The clock of a browser is coarse, so the page takes the time of many passes and compares only medians.
set -eu
[ $# -eq 3 ] || { echo "usage: $0 <commit-a> <commit-b> <directory>" >&2; exit 2; }
here=$(cd "$(dirname "$0")" && pwd)
repo=$(dirname "$(dirname "$here")")
mkdir -p "$3"
out=$(cd "$3" && pwd)
for arm in a b; do
	commit=$1
	[ "$arm" = a ] || commit=$2
	mkdir -p "$out/$arm"
	git -C "$repo" archive "$commit" include | tar -x -C "$out/$arm"
	git -C "$repo" rev-parse --short=7 --verify "$commit^{commit}" > "$out/$arm/id"
done
podman run --rm --network none -v "$here":/kernel:ro -v "$out":/out localhost/compiler bash /kernel/build_in_container.sh
python3 -I "$here/write_the_page.py" "$here/page.html" "$out"
