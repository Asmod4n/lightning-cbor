set -eu
here=/tmp/claude-0/s/179525844690/scratchpad/tu
libs=$here/lib
mkdir -p "$libs"
cp -L /usr/lib/x86_64-linux-gnu/libsimdutf.so.39 /usr/lib/x86_64-linux-gnu/libc.so.6 /usr/lib/x86_64-linux-gnu/libm.so.6 "$libs/"
cp -L /usr/lib64/ld-linux-x86-64.so.2 "$libs/"
cmake -S /tmp/claude-0/s/179525844690/scratchpad/typed-userland -B "$here/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
	-DCMAKE_CXX_COMPILER=g++-16 -DLIGHTNING_CBOR_DIR=/home/user/lightning-cbor \
	"-DCMAKE_EXE_LINKER_FLAGS=-static-libstdc++ -static-libgcc -Wl,--dynamic-linker=$libs/ld-linux-x86-64.so.2 -Wl,-rpath,$libs"
cmake --build "$here/build"
