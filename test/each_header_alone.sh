#!/bin/bash
# usage: test/each_header_alone.sh
# Compiles each header of the library alone, with g++-16 at C++26 and clang++-23 at C++23, and prints the ones that
# do not compile. The tests have a precompiled header, and it hides an include that a header of the library misses.
# The image has no GMP, so gmp.hpp is left out.
set -u
here=$(cd "$(dirname "$0")" && pwd)
repo=$(dirname "$here")
podman run --rm --network none -v "$repo":/w:ro,z -w /w/include localhost/compiler bash -c '
set -u
compile() {
	compiler="clang++-23 -std=c++23"
	[ "$2" = gxx ] && compiler="g++-16 -std=c++26 -freflection"
	if ! found=$(echo "#include <$1>" | $compiler -Wall -Wextra -Werror -I. -isystem /w/third_party/pfr/include -fsyntax-only -x c++ - 2>&1); then
		echo "$1 does not compile alone with $2:"
		echo "$found" | head -5
		return 1
	fi
}
export -f compile
headers=$(find cbor -name "*.hpp" ! -name gmp.hpp | sort)
for header in $headers; do printf "%s gxx\n%s clang\n" "$header" "$header"; done |
	xargs -P "$(nproc)" -L 1 bash -c "compile \$0 \$1" || exit 1
echo "each of $(echo "$headers" | wc -l) headers compiles alone"'
