#!/bin/sh
# Runs the encode driver that build.sh built.
exec "$INTEROP_WORK/target/debug/encode" "$@"
