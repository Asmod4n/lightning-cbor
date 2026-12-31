#!/bin/bash
# Runs inside of localhost/typed-userland-build. The program brings the C library of the image, so it runs outside of it.
set -eu
mkdir -p /home/user/typed-userland-tools/lib
cp -L /usr/lib/x86_64-linux-gnu/libsimdutf.so.[0-9]* /usr/lib/x86_64-linux-gnu/libc.so.6 \
	/usr/lib/x86_64-linux-gnu/libm.so.6 /usr/lib64/ld-linux-x86-64.so.2 /home/user/typed-userland-tools/lib/
cmake -S /home/user/typed-userland -B /home/user/typed-userland-tools/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
	-DCMAKE_CXX_COMPILER=g++-16 -DLIGHTNING_CBOR_DIR=/home/user/lightning-cbor \
	"-DCMAKE_EXE_LINKER_FLAGS=-static-libstdc++ -static-libgcc -Wl,--dynamic-linker=/home/user/typed-userland-tools/lib/ld-linux-x86-64.so.2 -Wl,-rpath,/home/user/typed-userland-tools/lib"
cmake --build /home/user/typed-userland-tools/build --target typed-userland list-of-the-secrets
