#!/bin/bash
# Usage: images/update.sh [name...]   (default: compiler floor verification)
# Builds each image from images/<name>/Containerfile with the current packages of Debian sid into <name>:next, and
# tags it <name>:latest when the build succeeds. A build that fails keeps
# the old image. A file from outside the distribution stands in images/<name>/URLS as "<file> <url>" and in
# images/<name>/SHA256SUMS with its checksum; it is downloaded into the context of the build and checked. A build starts only when at least 10 GB of the disk are free (owner 2026-11-21). Each log lies in
# /tmp/claude-0/images-update/<name>.log. Exits 1 when a build failed or was
# skipped.
set -uo pipefail
here=$(cd "$(dirname "$0")" && pwd)
logs=/tmp/claude-0/images-update
mkdir -p "$logs"
exec 9> /tmp/claude-0/images.lock
flock 9
least_free_kib=$((10 * 1024 * 1024))
free_kib() { df --output=avail -k / | tail -1 | tr -dc '0-9'; }
status=0
for name in ${@:-compiler floor verification}; do
  podman image exists "localhost/$name:next" && podman rmi "localhost/$name:next" > "$logs/$name.rmi.log" 2>&1
  if [ "$(free_kib)" -lt "$least_free_kib" ]; then
    echo "$name: skipped, $(( $(free_kib) / 1024 / 1024 )) GB of the disk are free (at least 10 GB needed)"
    status=1
    continue
  fi
  context=$logs/$name.context
  rm -rf "${context:?}"
  mkdir -p "$context"
  cp "$here/$name/Containerfile" "$context/"
  if [ -f "$here/$name/SHA256SUMS" ]; then
    cp "$here/$name/SHA256SUMS" "$context/"
    while read -r f url; do
      curl -fsSL -m 900 -o "$context/$f" "$url" >> "$logs/$name.log" 2>&1 || true
    done < "$here/$name/URLS"
    if ! (cd "$context" && sha256sum -c SHA256SUMS) >> "$logs/$name.log" 2>&1; then
      echo "$name: failed, the downloaded files do not match SHA256SUMS, see $logs/$name.log"
      status=1
      continue
    fi
  fi
  pull=always
  grep -q '^FROM localhost/' "$context/Containerfile" && pull=never
  if podman build --pull=$pull --no-cache -t "localhost/$name:next" "$context" > "$logs/$name.log" 2>&1; then
    podman tag "localhost/$name:next" "localhost/$name:latest"
    podman rmi "localhost/$name:next" > "$logs/$name.rmi.log" 2>&1
    echo "$name: built"
  else
    echo "$name: failed, the old image stays, see $logs/$name.log"
    status=1
  fi
  rm -rf "${context:?}"
done
podman image prune -f > "$logs/prune.log" 2>&1
exit $status
