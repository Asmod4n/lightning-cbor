#!/bin/bash
# usage: test/clang_tidy.sh [all]
# Runs clang-tidy with the checks of .clang-tidy over the library. It prints each finding in the library once, and
# fails where there is one or where a file does not compile.
# With no argument it reads src/ and the example of the README, in some seconds. The guard before a commit runs it.
# clang-tidy reads a template only where a file uses it. With `all` it reads the library as the tests use it too. A
# run of `all` that passes leaves a stamp for the files as they stood at its start, and the guard before a push to
# dev looks for that stamp.
# The static analyzer of clang 23 crashes at a statement of Boost.PFR, so only src/ runs with it.
set -u
here=$(cd "$(dirname "$0")" && pwd)
repo=$(dirname "$here")
stamp=$(python3 "$repo/.claude/hooks/key_of_the_tested_files.py")-clang-tidy
podman run --rm -v "$repo":/w:ro,z localhost/compiler bash -c '
set -u
cd /w
mkdir /tmp/out
check() {
	name=/tmp/out/$(echo "$1" | tr / _)
	analyzer=--checks=-clang-analyzer-*
	case $1 in src/*) analyzer=--quiet ;; esac
	clang-tidy-23 --quiet "$analyzer" "$1" -- -std=c++23 -D_GLIBCXX_ASSERTIONS -DCBOR_HAS_SIMDUTF -Iinclude -isystem third_party/pfr/include \
		$(cat cmake/limits-of-a-constant-clang.txt) > "$name.txt" 2>&1
	exit=$?
	if [ "$exit" -gt 1 ] || { [ "$exit" != 0 ] && ! grep -qE "^[^ ]+: (warning|error):" "$name.txt"; } ||
		grep -q "clang-diagnostic-error" "$name.txt"; then
		{ echo "clang-tidy did not run to its end: $1"; head -20 "$name.txt"; } > "$name.stopped"
	fi
}
export -f check
files="src/edn.cpp src/edn_stream_parser.cpp src/parse_edn.cpp test/install/example.cpp"
if [ "$1" = all ]; then
	files="$files test/test.cpp test/declarations.cpp"
fi
printf "%s\n" $files | xargs -P "$(nproc)" -I{} bash -c "check {}"
findings=$(cat /tmp/out/*.txt | grep -E "^(/w/)?(include|src|test/install)/[^ ]+: (warning|error):" | sort -u)
[ -n "$findings" ] && echo "$findings"
stopped=$(find /tmp/out -name "*.stopped" -exec cat {} +)
[ -n "$stopped" ] && echo "$stopped"
echo "clang-tidy: $(echo "$findings" | grep -c .) findings, $(echo $files | wc -w) files read"
[ -z "$findings$stopped" ]' clang_tidy "${1:-}" || exit 1
if [ "${1:-}" = all ]; then
	mkdir -p "$(dirname "$stamp")"
	touch "$stamp"
fi
