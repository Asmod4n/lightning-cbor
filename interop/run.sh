#!/bin/bash
# usage: interop/run.sh [<partner>...]
# Compares the library with the other CBOR libraries of the image localhost/interop, in both directions: the
# partners read what the library wrote, and the library reads what the partners wrote. interop/image.sh builds the
# image. This run is not a part of test/run.sh.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repo=$(dirname "$here")
run=$(IFS=-; echo "${*:-all}")
out=${CBOR_BUILD_ROOT:-/home/user/lightning-cbor-build}/interop/$run
mkdir -p "$out"
podman run --rm --network none -v "$repo":/w:ro,Z -v "$out":/out:Z localhost/interop python3 -I /w/interop/run.py /w /out "$@"
