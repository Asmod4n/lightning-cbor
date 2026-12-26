#!/bin/bash
# usage: run.sh <command in the container> [arguments]
exec podman run --rm -v /home/user/lightning-cbor:/w:ro -v /tmp/claude-0/s/179525844690/scratchpad/l1i:/l \
	-v /tmp/claude-0/s/179525844690/scratchpad/l1i/others:/others:ro localhost/l1i "$@"
