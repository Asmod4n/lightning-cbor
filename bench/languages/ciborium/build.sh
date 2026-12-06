#!/bin/sh
# Builds the driver in BENCH_WORK with the release profile, off-line, from the crates of the image.
set -eu
mkdir -p "$BENCH_WORK/source/.cargo"
cp -r Cargo.toml src "$BENCH_WORK/source/"
cp cargo-config.toml "$BENCH_WORK/source/.cargo/config.toml"
cd "$BENCH_WORK/source"
CARGO_HOME="$BENCH_WORK/cargo-home" CARGO_TARGET_DIR="$BENCH_WORK/target" cargo build --release --jobs "$BENCH_JOBS"
cp "$BENCH_WORK/target/release/bench-ciborium" "$BENCH_WORK/driver"
