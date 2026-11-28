#!/bin/bash
# Runs a command in the pinned cross container with the Phase 2 toolchain on
# PATH (mips-linux-musl-gcc etc., built into the docker volume vajra-cross).
# Usage: toolchain/run-cross.sh make -C modules/vajra-core CC=mips-linux-musl-gcc
# The repo is mounted at /src; the toolchain volume at /x.
set -uo pipefail
export MSYS_NO_PATHCONV=1
ROOT=$(cd "$(dirname "$0")/.." && { pwd -W 2>/dev/null || pwd; })
IMG=vajra-cross:24.04
VOL=vajra-cross

docker build -q -t $IMG -f "$ROOT/toolchain/cross.Dockerfile" "$ROOT/toolchain" >/dev/null || exit 1
docker volume create $VOL >/dev/null 2>&1
exec docker run --rm -v "$ROOT:/src" -v "$VOL:/x" \
	-e 'PATH=/x/cross/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin' \
	-w /src $IMG "$@"
