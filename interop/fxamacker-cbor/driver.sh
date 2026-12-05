#!/bin/sh
# Runs the driver that the first argument names, from the directory INTEROP_WORK, with the other arguments.
set -eu
driver=$1
shift
exec "$INTEROP_WORK/$driver" "$@"
