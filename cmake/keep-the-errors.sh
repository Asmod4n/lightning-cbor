#!/bin/sh
# usage: keep-the-errors.sh <file> <compiler> [<argument>...]
# Runs the compiler, writes what it says on stderr into the file and to stderr, and ends with its status.
errors=$1
shift
"$@" 2> "$errors"
status=$?
cat "$errors" >&2
exit $status
