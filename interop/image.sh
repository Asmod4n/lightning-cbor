#!/bin/bash
# usage: interop/image.sh
# Builds the image localhost/interop. It fetches the two partners that have no package of the distribution from
# their origin at a named release, and stops when a fetched file is not the one that this file names.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
context=${INTEROP_CONTEXT:-/home/user/lightning-cbor-build/interop-image}
qcbor_tag=v1.7.0
qcbor_commit=7a2f7e66b3a61cf62444bf981a2c1efc0f5f6faa
cbor_x_version=1.6.9
cbor_x_sha256=d647d73cc6e97744554f84d1ce0a0111f58633f6883f1e7c175ea10b27284924
mkdir -p "$context"
if [ ! -d "$context/qcbor" ]; then
	git clone --quiet --depth 1 --branch "$qcbor_tag" https://github.com/laurencelundblade/QCBOR "$context/qcbor"
fi
[ "$(git -C "$context/qcbor" rev-parse HEAD)" = "$qcbor_commit" ] || { echo "QCBOR $qcbor_tag is not commit $qcbor_commit" >&2; exit 1; }
if [ ! -d "$context/cbor-x" ]; then
	curl -sS -o "$context/cbor-x.tgz" "https://registry.npmjs.org/cbor-x/-/cbor-x-$cbor_x_version.tgz"
	echo "$cbor_x_sha256  $context/cbor-x.tgz" | sha256sum -c -
	mkdir "$context/cbor-x"
	tar -xzf "$context/cbor-x.tgz" -C "$context/cbor-x" --strip-components=1
fi
cp "$here/Containerfile" "$context/Containerfile"
podman build -t localhost/interop "$context"
podman run --rm localhost/interop cat /interop-packages
