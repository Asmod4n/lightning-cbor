#!/bin/sh
# Builds the two drivers in INTEROP_WORK, because the partner directory is read-only at run time.
set -eu
for driver in decode encode; do
	gcc -std=c17 -O1 -Wall -Wextra -Werror "$driver.c" -ltinycbor -o "$INTEROP_WORK/$driver"
done
