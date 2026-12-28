#!/bin/bash
# usage: test/fuzz/run.sh <target> <seconds> <directory>
# Builds test/fuzz/<target>.cpp with clang++-23, libFuzzer, ASan and UBSan and the warnings of the tests, and runs
# it for <seconds>. The binary, the corpus, the findings and the log stay in <directory>, outside the container.
# TEST_IMAGE names the image, compiler when it is not set.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repo=$(dirname "$(dirname "$here")")
mkdir -p "$3/corpus" "$3/found"
out=$(cd "$3" && pwd)
podman run --rm -v "$repo":/w:ro,Z -v "$out":/out:Z -w /w -e NAME="$1" -e SECONDS_OF_THE_RUN="$2" \
	-e ASAN_OPTIONS="abort_on_error=1:halt_on_error=1:detect_stack_use_after_return=1:max_malloc_fill_size=1073741824:quarantine_size_mb=16" \
	-e UBSAN_OPTIONS="halt_on_error=1:abort_on_error=1:print_stacktrace=1" "localhost/${TEST_IMAGE:-compiler}" bash -c '
set -eu
W="$(tr "\n" " " < cmake/warnings-always.txt) $(tr "\n" " " < cmake/warnings-clang.txt)"
clang++-23 -std=c++23 $W -Werror -O1 -g -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=all -Iinclude -isystem third_party/pfr/include \
	"test/fuzz/$NAME.cpp" -o "/out/$NAME"
cd /out
if "./$NAME" -max_total_time="$SECONDS_OF_THE_RUN" -timeout=20 -rss_limit_mb=2048 -artifact_prefix=found/ corpus > log.txt 2>&1; then
	echo "$NAME: no finding in $SECONDS_OF_THE_RUN s"
	grep "DONE" log.txt
else
	tail -40 log.txt
	echo "$NAME: a finding, see $PWD/found"
	exit 1
fi'
