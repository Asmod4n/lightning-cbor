#!/bin/bash
# usage: test/run.sh [<test file or directory>]...
# Builds the named test files at -O0 in podman and runs them, and nothing else. SANITIZERS=ON adds ASan and UBSan,
# in a directory of its own. CCACHE_DIR names the directory of ccache and CCACHE_MAXSIZE its size. A test file is
# test/<specification>/<section>.cpp, test/<specification>/<section>/<data type>.cpp, test/library/<name>.cpp,
# test/does_not_compile/<name>.cpp, test/interop.cpp or test/u8string_with_no_utf8_check.cpp. A directory stands for
# each test file in it.
# With no argument it takes the test files that differ from origin/dev, in the commits and in the working tree, and
# the test files that include a header of the tests that differs.
# TEST_BUILDS names the pairs of a compiler and a standard, "g++-16 26" when it is not set. CBOR_BUILD_ROOT names
# the directory of the builds. TEST_IMAGE names the image. INTEROP_TEST=OFF leaves out the test against
# nlohmann/json, for an image without it. HARDENED=OFF takes the checks of libstdc++ away, which it makes by itself
# at -O0, and so the check of a std::u8string, in a directory of its own. GMP=ON builds the library with GMP, in a directory of its own, for the image bignums.
# UNITY_BUILD=ON compiles the files of one chapter as one file, in a directory of its own. That is faster for a run
# of every test, and slower for a run of a few.
# A run that passes leaves a stamp for the files as they stood at its start; the guard before a push to dev looks
# for that stamp.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repo=$(dirname "$here")
root=${CBOR_BUILD_ROOT:-/home/user/lightning-cbor-build}/test
image=${TEST_IMAGE:-compiler}
stamp=$(python3 "$repo/.claude/hooks/key_of_the_tested_files.py")
if [ $# -eq 0 ]; then
	mapfile -t changed < <( (git -C "$repo" diff --name-only --diff-filter=d origin/dev -- test; git -C "$repo" ls-files -o --exclude-standard -- test) | sort -u)
	declare -A is_known=()
	while [ ${#changed[@]} -gt 0 ]; do
		users=()
		for file in "${changed[@]}"; do
			[ -z "${is_known[$file]:-}" ] || continue
			is_known[$file]=yes
			if [[ $file == *.hpp ]]; then
				mapfile -t -O ${#users[@]} users < <(cd "$repo" && grep -rlF "#include \"$(basename "$file")\"" test)
			fi
		done
		changed=(${users[@]+"${users[@]}"})
	done
	mapfile -t changed < <(printf '%s\n' "${!is_known[@]}" | grep -E '\.cpp$' | grep -vE '^test/(main\.cpp$|fuzz/|install/)' | sort)
	set -- ${changed[@]+"${changed[@]}"}
fi
if [ $# -eq 0 ]; then
	echo "no test file differs from origin/dev: name the test files that run the changed code" >&2
	exit 2
fi
files=()
for file in "$@"; do
	[ -e "$repo/$file" ] || { echo "$file: no such test file" >&2; exit 2; }
	mapfile -t -O ${#files[@]} files < <(cd "$repo" && find "${file%/}" -name '*.cpp' | sort)
done
tests=$(IFS=';'; echo "${files[*]}")
read -r -a builds <<< "${TEST_BUILDS:-g++-16 26}"
cache=${CCACHE_DIR:-/home/user/.ccache}
mkdir -p "$root" "$cache"
podman run --rm -v "$repo":/w:ro,Z -v "$root":/b:Z -v "$cache":/ccache:z -e CCACHE_DIR=/ccache -e CCACHE_MAXSIZE="${CCACHE_MAXSIZE:-10G}" \
	-e CCACHE_SLOPPINESS=pch_defines,time_macros,include_file_mtime,include_file_ctime -e SANITIZERS="${SANITIZERS:-OFF}" -e LINES_OF_ERRORS="${LINES_OF_ERRORS:-12}" -e INTEROP_TEST="${INTEROP_TEST:-ON}" -e HARDENED="${HARDENED:-ON}" -e GMP="${GMP:-OFF}" -e UNITY_BUILD="${UNITY_BUILD:-OFF}" -e CBOR_TESTS="$tests" "localhost/$image" \
	bash /w/test/build-and-test.sh "${builds[@]}"
mkdir -p "$(dirname "$stamp")"
touch "$stamp"
