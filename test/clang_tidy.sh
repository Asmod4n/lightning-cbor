#!/bin/bash
# usage: test/clang_tidy.sh
# Runs clang-tidy with the checks of .clang-tidy over the library: over src/ and over the example of the README,
# which includes the headers and uses them. It prints each finding once, and fails where there is one or where
# clang-tidy does not run to its end. The guard before a push to main runs it.
# The static analyzer of clang 23 crashes at a statement of Boost.PFR, so the example runs without it.
set -u
here=$(cd "$(dirname "$0")" && pwd)
repo=$(dirname "$here")
podman run --rm -v "$repo":/w:ro,z localhost/compiler bash -c '
set -u
cd /w
check() {
	name=$1; file=$2; shift 2
	clang-tidy-23 --quiet "$@" "$file" -- -std=c++23 -D_GLIBCXX_ASSERTIONS -Iinclude > "/tmp/$name.txt" 2>&1
	echo "$?" > "/tmp/$name.exit"
}
check edn src/edn.cpp &
check example test/install/example.cpp "--checks=-clang-analyzer-*" &
wait
failed=0
for name in edn example; do
	findings=$(grep -E "^[^ ]+: (warning|error):" "/tmp/$name.txt" | sort -u)
	echo "$findings" >> /tmp/findings.txt
	if [ "$(cat "/tmp/$name.exit")" != 0 ]; then
		failed=1
		if [ -z "$findings" ] || [ "$(cat "/tmp/$name.exit")" -gt 1 ]; then
			head -20 "/tmp/$name.txt"
			echo "clang-tidy did not run to its end: $name"
		fi
	fi
done
grep . /tmp/findings.txt | sort -u
echo "clang-tidy: $(grep . /tmp/findings.txt | sort -u | wc -l) findings"
exit $failed'
