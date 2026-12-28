#!/bin/bash
# usage: test/install.sh [<compiler> <standard>]...
# Installs the library into a prefix inside the container, builds test/install/example.cpp, the example of the
# README, against it through find_package, and runs it. With no arguments: g++-16 at C++26 and clang++-23 at
# C++23. TEST_IMAGE names the image, compiler when it is not set. An empty directory hides the Boost of the image,
# so the example compiles only with the Boost.PFR that the library installs.
set -u
if [ "$#" -eq 0 ]; then
	set -- g++-16 26 clang++-23 23
fi
here=$(cd "$(dirname "$0")" && pwd)
repo=$(dirname "$here")
podman run --rm --mount type=tmpfs,destination=/usr/include/boost -v "$repo":/w:ro,Z "localhost/${TEST_IMAGE:-compiler}" bash -c '
set -u
failed=0
while [ "$#" -ge 2 ]; do
	cxx=$1; std=$2; shift 2
	flags=""
	[ "$cxx" = g++-16 ] && flags=-freflection
	if cmake -S /w -B "/tmp/lib-$cxx" -G Ninja -DCMAKE_CXX_COMPILER="$cxx" -DCMAKE_INSTALL_PREFIX="/tmp/prefix-$cxx" -DBUILD_TESTING=OFF > "/tmp/lib-$cxx.log" 2>&1 \
		&& cmake --build "/tmp/lib-$cxx" >> "/tmp/lib-$cxx.log" 2>&1 \
		&& cmake --install "/tmp/lib-$cxx" >> "/tmp/lib-$cxx.log" 2>&1 \
		&& cmake -S /w/test/install -B "/tmp/example-$cxx" -G Ninja -DCMAKE_CXX_COMPILER="$cxx" -DCMAKE_CXX_STANDARD="$std" -DCMAKE_CXX_FLAGS="$flags" -DCMAKE_PREFIX_PATH="/tmp/prefix-$cxx" >> "/tmp/lib-$cxx.log" 2>&1 \
		&& cmake --build "/tmp/example-$cxx" >> "/tmp/lib-$cxx.log" 2>&1 \
		&& "/tmp/example-$cxx/example"; then
		echo "$cxx: the installed library builds the example"
	else
		tail -30 "/tmp/lib-$cxx.log"
		echo "$cxx: failed"
		failed=1
	fi
done
exit $failed' bash "$@"
