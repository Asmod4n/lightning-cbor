#!/bin/sh
# Builds the driver into BENCH_WORK, off-line, from the packages of the image. The go command writes beside the
# module file, and this directory is read-only, so the module file is copied.
set -eu
cp go.mod "$BENCH_WORK/go.mod"
export GOPROXY=off GOFLAGS=-mod=mod GOTOOLCHAIN=local GOCACHE="$BENCH_WORK/gocache"
exec go build -p "$BENCH_JOBS" -modfile="$BENCH_WORK/go.mod" -o "$BENCH_WORK/driver" .
