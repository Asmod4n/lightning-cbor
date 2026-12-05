#!/bin/sh
# Builds the two drivers into the directory INTEROP_WORK, off-line, from the packages of the image.
# The go command writes beside the module file, and this directory is read-only, so the module file is copied.
set -eu
cp go.mod "$INTEROP_WORK/go.mod"
export GOPROXY=off GOFLAGS=-mod=mod GOTOOLCHAIN=local GOCACHE="$INTEROP_WORK/gocache"
exec go build -p "$INTEROP_JOBS" -modfile="$INTEROP_WORK/go.mod" -o "$INTEROP_WORK/" ./decode ./encode
