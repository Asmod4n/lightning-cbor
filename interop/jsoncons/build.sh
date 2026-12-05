#!/bin/sh
# Builds the decode driver in INTEROP_WORK, because the partner directory is read-only at run time.
set -eu
g++-16 -std=c++23 -O1 -Wall -Wextra -Werror decode.cpp -o "$INTEROP_WORK/decode"
