#!/bin/bash
# Builds vajra-init against musl and runs it as real PID 1 in a container.
# Usage (from repo root, needs Docker): tests/vajra-core/test-init.sh
set -uo pipefail
export MSYS_NO_PATHCONV=1   # Git Bash on Windows: don't rewrite container paths
ROOT=$(cd "$(dirname "$0")/../.." && { pwd -W 2>/dev/null || pwd; })   # pwd -W: D:/... form for Docker on Windows
IMG=vajra-dev:24.04
fail=0

docker build -q -t $IMG -f "$ROOT/toolchain/dev.Dockerfile" "$ROOT/toolchain" >/dev/null || exit 1
docker run --rm -v "$ROOT:/src" $IMG sh -c \
	'make -s -C /src/modules/vajra-core clean vajra-init CC=musl-gcc && chmod 755 /src/tests/vajra-core/etc/*.sh /src/tests/vajra-core/etc/rc.*' \
	|| { echo "FAIL: build"; exit 1; }
echo "binary: $(stat -c %s "$ROOT/modules/vajra-core/vajra-init") bytes (static, musl, x86_64 host build)"

# 1. Refuses to run when not PID 1.
out=$(docker run --rm -v "$ROOT:/src" $IMG sh -c '/src/modules/vajra-core/vajra-init; echo rc=$?' 2>&1)
if grep -q "must run as PID 1" <<<"$out" && grep -q "rc=1" <<<"$out"; then echo "PASS not-pid1 refused"; else echo "FAIL not-pid1: $out"; fail=1; fi

# 2. Full lifecycle as PID 1.
start=$(date +%s)
log=$(timeout 60 docker run --rm -v "$ROOT/tests/vajra-core/etc:/etc/vajra:ro" \
	-v "$ROOT/modules/vajra-core/vajra-init:/sbin/vajra-init:ro" \
	--entrypoint /sbin/vajra-init $IMG 2>&1)
rc=$?
dur=$(( $(date +%s) - start ))
echo "$log" > "$ROOT/tests/vajra-core/last-run.log"

check() { if grep -qE "$2" <<<"$log"; then echo "PASS $1"; else echo "FAIL $1 (missing: $2)"; fail=1; fi; }
check "starts"             "VAJRA init starting"
check "hostname read"      "hostname: vajra-test"
check "rc.boot runs"       "rc.boot ran"
check "service started"    "started steady \(pid [0-9]+\)"
check "backoff 1s"         "restarting flappy in 1 s"
check "backoff 2s"         "restarting flappy in 2 s"
check "backoff 4s"         "restarting flappy in 4 s"
check "rejects relative"   "services line 5: command must be an absolute path"
check "orphans reaped"     "^zombies=0$"
check "shutdown on TERM"   "shutting down \(reboot\)"
check "rc.shutdown runs"   "rc.shutdown ran"
check "steady terminated"  "steady \(pid [0-9]+\) killed by signal 15"
if grep -q "restarting steady" <<<"$log"; then echo "FAIL no restart during shutdown"; fail=1; else echo "PASS no restart during shutdown"; fi
if [ $rc -eq 0 ] && [ $dur -lt 20 ]; then echo "PASS clean exit (rc=$rc, ${dur}s)"; else echo "FAIL exit rc=$rc after ${dur}s"; fail=1; fi

[ $fail -eq 0 ] && echo "ALL PASS" || echo "SOME FAILED (log: tests/vajra-core/last-run.log)"
exit $fail
