#!/bin/bash
# usage: test/run.sh [<compiler> <standard>]...
# Builds the tests with ASan and UBSan at -O0 in podman and runs them, one build after the other. With no
# argument it runs the two builds that differ most: g++-16 at C++26, which reads members through reflection,
# and clang++-23 at C++23, which reads them through Boost.PFR. CBOR_BUILD_ROOT names the directory of the builds.
# TEST_IMAGE names the image. INTEROP_TEST=OFF leaves out the test against nlohmann/json, for an image without it.
# UTF8CHECKS=OFF builds the library with no check of a std::u8string, in a directory of its own.
# GMP=ON builds the library with GMP, in a directory of its own, for the image bignums.
# A run with no argument that passes leaves a stamp for the files as they stood at its start; the guard before a
# push to dev looks for that stamp.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repo=$(dirname "$here")
root=${CBOR_BUILD_ROOT:-/home/user/lightning-cbor-build}/test
image=${TEST_IMAGE:-compiler}
stamp=
[ $# -gt 0 ] || stamp=$(python3 "$repo/.claude/hooks/key_of_the_tested_files.py")
[ $# -gt 0 ] || set -- g++-16 26 clang++-23 23
[ $(($# % 2)) -eq 0 ] || { echo "usage: $0 [<compiler> <standard>]..." >&2; exit 2; }
mkdir -p "$root"
podman run --rm -v "$repo":/w:ro,Z -v "$root":/b:Z -e LINES_OF_ERRORS="${LINES_OF_ERRORS:-12}" -e INTEROP_TEST="${INTEROP_TEST:-ON}" -e UTF8CHECKS="${UTF8CHECKS:-ON}" -e GMP="${GMP:-OFF}" "localhost/$image" \
	bash /w/test/build-and-test.sh "$@"
if [ -n "$stamp" ]; then
	mkdir -p "$(dirname "$stamp")"
	touch "$stamp"
fi
