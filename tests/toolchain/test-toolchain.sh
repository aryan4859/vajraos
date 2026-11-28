#!/bin/bash
# Phase 2 exit test (docs/DEVELOPMENT.md): builds the mips-linux-musl toolchain
# and proves it — a static MIPS binary it compiled runs under qemu-mips -cpu
# 24Kc — then cross-builds vajra-core and runs vajra-init's own PID 1 guard
# under the same emulator.
# Usage (from repo root, needs Docker): tests/toolchain/test-toolchain.sh
# First run downloads ~270 MB of sources and compiles binutils/GCC/musl
# (about an hour). It resumes if interrupted; later runs take under a minute.
set -uo pipefail
export MSYS_NO_PATHCONV=1   # Git Bash on Windows: don't rewrite container paths
ROOT=$(cd "$(dirname "$0")/../.." && { pwd -W 2>/dev/null || pwd; })   # pwd -W: D:/... form for Docker on Windows
IMG=vajra-cross:24.04
VOL=vajra-cross
LOGDIR=$ROOT/tests/toolchain
fail=0

docker build -q -t $IMG -f "$ROOT/toolchain/cross.Dockerfile" "$ROOT/toolchain" >/dev/null || exit 1
docker volume create $VOL >/dev/null 2>&1

echo "=== build (resumable; state in docker volume $VOL)"
if ! docker run --rm -v "$ROOT:/src:ro" -v "$VOL:/x" $IMG bash /src/toolchain/build.sh; then
	docker run --rm -v "$VOL:/x" -v "$LOGDIR:/out" $IMG sh -c \
		'for f in /x/logs/*.log; do echo "==== $f"; tail -n 80 "$f"; done > /out/last-build.log' || true
	echo "FAIL: build (last 80 lines per stage: tests/toolchain/last-build.log)"
	exit 1
fi

check() { # output pattern name
	if grep -qE -- "$2" <<<"$1"; then
		echo "PASS $3"
	else
		echo "FAIL $3 (missing: $2)"
		printf '%s\n' "$1" | sed 's/^/  | /' | head -n 15
		fail=1
	fi
}

# 1. Identity: the compiler exists, targets mips-linux-musl, defaults to 24Kc.
out=$(docker run --rm -v "$VOL:/x" $IMG sh -c \
	'export PATH=/x/cross/bin:$PATH
	 mips-linux-musl-gcc -dumpmachine
	 mips-linux-musl-gcc -dumpfullversion
	 mips-linux-musl-gcc -Q --help=target | grep -- "-march="' 2>&1)
check "$out" "^mips-linux-musl$" "dumpmachine is mips-linux-musl"
check "$out" "^14\.4\.0$" "gcc 14.4.0"
check "$out" "-march=.*24kc" "default -march=24kc"

# 2. Exit criteria: static big-endian soft-float MIPS from one sysroot
#    (musl + kernel UAPI headers), executed by a 24Kc under qemu.
out=$(docker run --rm -v "$VOL:/x" -v "$ROOT:/src:ro" $IMG sh -c \
	'set -e
	 export PATH=/x/cross/bin:$PATH
	 cp /src/tests/toolchain/hello.c /x/work/
	 cd /x/work
	 mips-linux-musl-gcc -Os -static -o hello hello.c
	 file hello
	 readelf -A hello | grep ABI_FP
	 qemu-mips -cpu 24Kc ./hello' 2>&1)
check "$out" "ELF 32-bit MSB executable, MIPS" "big-endian MIPS executable"
check "$out" "statically linked" "statically linked"
check "$out" "Soft float" "soft-float (24Kc has no FPU)"
check "$out" "hello vajra: IFLA_IFNAME=[0-9]+" "runs under qemu-mips -cpu 24Kc"

# 3. The module this toolchain exists for: vajra-core builds for the target,
#    and vajra-init refuses to run as anything but PID 1 — under qemu too.
out=$(docker run --rm -v "$VOL:/x" -v "$ROOT:/src" $IMG sh -c \
	'set -e
	 export PATH=/x/cross/bin:$PATH
	 make -s -C /src/modules/vajra-core clean all CC=mips-linux-musl-gcc
	 stat -c %s /src/modules/vajra-core/vajra-init | sed "s/^/vajra-init bytes: /"
	 file /src/modules/vajra-core/vajra-init
	 set +e
	 qemu-mips -cpu 24Kc /src/modules/vajra-core/vajra-init
	 echo "rc=$?"' 2>&1)
check "$out" "ELF 32-bit MSB executable, MIPS" "vajra-init cross-builds (MIPS BE)"
check "$out" "statically linked" "vajra-init statically linked"
check "$out" "must run as PID 1" "vajra-init PID 1 guard works under qemu"
check "$out" "rc=1$" "vajra-init exits 1 when not PID 1"
bytes=$(grep -oE "vajra-init bytes: [0-9]+" <<<"$out" | grep -oE "[0-9]+$")
[ -n "$bytes" ] && echo "info  vajra-init (MIPS, -Os -static -s): $bytes bytes"

echo
[ $fail -eq 0 ] && echo "ALL PASS" || echo "SOME FAILED"
exit $fail
