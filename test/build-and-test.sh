#!/bin/bash
# The part of test/run.sh that runs in the container: for each pair of a compiler and a standard, one build in
# /b of the test files that CBOR_TESTS names, and their tests. It prints the errors of a build that fails, the result of the tests and the seconds.
# ccache keeps the object files in CCACHE_DIR. The flags of the precompiled header are the ones that its manual names.
set -u
failed=0
while [ $# -ge 2 ]; do
	compiler=$1
	standard=$2
	shift 2
	name=$compiler-$standard
	flags="-O0 -g"
	if [ "$HARDENED" = OFF ]; then
		name=$name-not-hardened
		flags="$flags -D_GLIBCXX_NO_ASSERTIONS"
	fi
	[ "$GMP" = OFF ] || name=$name-gmp
	[ "$UNITY_BUILD" = OFF ] || name=$name-unity-build
	if [ "$SANITIZERS" = ON ]; then
		name=$name-sanitizers
		flags="$flags -fsanitize=address,undefined -fno-sanitize-recover=all"
	fi
	launcher=
	if command -v ccache > "/b/$name.ccache.log"; then
		launcher=ccache
		case $compiler in
		clang*) flags="$flags -Xclang -fno-pch-timestamp" ;;
		*) flags="$flags -fpch-preprocess" ;;
		esac
	fi
	start=$EPOCHSECONDS
	if ! cmake -S /w -B "/b/$name" -G Ninja -DCMAKE_CXX_COMPILER="$compiler" -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_COMPILER_LAUNCHER="$launcher" \
		-DWITH_GMP="$GMP" -DWITH_INTEROP_TEST="$INTEROP_TEST" -DCMAKE_CXX_STANDARD="$standard" "-DCBOR_TESTS=$CBOR_TESTS" \
		-DCMAKE_UNITY_BUILD="$UNITY_BUILD" \
		"-DCMAKE_CXX_FLAGS=$flags" > "/b/$name.cmake.log" 2>&1; then
		tail -n 5 "/b/$name.cmake.log"
		failed=1
	elif ! ninja -C "/b/$name" > "/b/$name.build.log" 2>&1; then
		grep -E ' error[: ]' "/b/$name.build.log" | head -n "$LINES_OF_ERRORS" | cut -c1-260
		echo "$name: the build failed"
		failed=1
	else
		(cd "/b/$name" && ctest > "/b/$name.test.log" 2>&1) || failed=1
		grep -E 'tests passed|Failed|\*\*\*' "/b/$name.test.log" | sed "s/^/$name: /"
		[ "$INTEROP_TEST" = ON ] || echo "$name: interop_test was not built"
	fi
	echo "$name: $((EPOCHSECONDS - start)) s"
done
exit $failed
