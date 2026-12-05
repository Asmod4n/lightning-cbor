#!/bin/sh
# Builds the two drivers in INTEROP_WORK, because the partner directory is read-only at run time.
set -eu
most_jobs=2
jobs=$((INTEROP_JOBS < most_jobs ? INTEROP_JOBS : most_jobs))
mkdir -p "$INTEROP_WORK/source/.cargo"
cp -r Cargo.toml src "$INTEROP_WORK/source/"
cp cargo-config.toml "$INTEROP_WORK/source/.cargo/config.toml"
cd "$INTEROP_WORK/source"
CARGO_HOME="$INTEROP_WORK/cargo-home" CARGO_TARGET_DIR="$INTEROP_WORK/target" cargo build --jobs "$jobs"
