#!/bin/bash
# The part of bench/webassembly/build.sh that runs in the container.
# The libraries of the distribution hold the exceptions of WebAssembly in the form with exnref (Safari 18.4, Chrome 137),
# and a module with both forms is refused, so the kernel takes the same form.
set -eu
flags="-std=c++26 -O2 -msimd128 -DNDEBUG -fwasm-exceptions -mllvm -wasm-use-legacy-eh=false -Wall -Wextra -Wpedantic -Werror"
for arm in a b; do
	clang++-23 --target=wasm32-wasip1 -mexec-model=reactor $flags -I/out/$arm/include \
		-o /out/$arm.wasm /kernel/kernel.cpp -L/usr/lib/wasm32-wasi/eh -lunwind -Wl,--strip-all,--gc-sections &
done
wait -n
wait -n
echo "$flags" > /out/flags
clang++-23 --version | sed -n 1p > /out/compiler
ls -l /out/a.wasm /out/b.wasm
