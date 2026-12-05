#!/bin/sh
# Runs the decode driver that build.sh built.
exec "$INTEROP_WORK/target/debug/decode" "$@"
