#!/bin/bash
# Phase 3 exit test (docs/DEVELOPMENT.md): "boots to a shell under QEMU malta
# (big-endian)". Builds a malta kernel with the VAJRA rootfs as initramfs
# (cached in the volume), boots it headless on a 24Kc, and checks the
# vajra-init + BusyBox evidence in the boot log.
# Usage (from repo root, needs Docker): tests/kernel/test-boot.sh
# First run builds a malta kernel (~10 min); delete
# /x/kernel/out/malta-vmlinux (volume vajra-cross) to force a rebuild.
set -uo pipefail
export MSYS_NO_PATHCONV=1   # Git Bash on Windows: don't rewrite container paths
ROOT=$(cd "$(dirname "$0")/../.." && { pwd -W 2>/dev/null || pwd; })
IMG=vajra-cross:24.04
VOL=vajra-cross

docker build -q -t $IMG -f "$ROOT/toolchain/cross.Dockerfile" "$ROOT/toolchain" >/dev/null || exit 1
docker volume create $VOL >/dev/null 2>&1

exec docker run --rm -v "$ROOT:/src" -v "$VOL:/x" \
	-e 'PATH=/x/cross/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin' \
	$IMG bash -uo pipefail -c '
fail=0
check() { if grep -qE -- "$2" <<<"$1"; then echo "PASS $3"; else echo "FAIL $3 (missing: $2)"; printf "%s\n" "$1" | sed "s/^/  | /" | head -n 25; fail=1; fi; }

# Rootfs staging must exist (the kernel embeds it as initramfs).
if [ ! -f /x/kernel/rootfs/init ]; then
	echo "=== building rootfs first (rootfs/build.sh)"
	bash /src/rootfs/build.sh || exit 1
fi

# Malta kernel (kept in the volume; delete /x/kernel/out/malta-vmlinux to rebuild).
VML=/x/kernel/out/malta-vmlinux
if [ ! -s "$VML" ]; then
	echo "=== building malta kernel (once, ~10 min)"
	. /src/toolchain/versions.sh
	M=/x/kernel/malta
	mkdir -p "$M/src" /x/kernel/out
	rm -rf "$M/src"; mkdir -p "$M/src"
	tar -C "$M/src" --strip-components=1 -xf "/x/src/linux-$LINUX_VER.tar.xz"
	cd "$M/src"
	make -s ARCH=mips CROSS_COMPILE=mips-linux-musl- malta_defconfig </dev/null >/dev/null
	F=$(mktemp)
	cat /src/kernel/config/vajra-malta.config > "$F"
	cat /src/kernel/config/vajra-initramfs.config >> "$F"
	echo "CONFIG_INITRAMFS_SOURCE=\"/x/kernel/rootfs\"" >> "$F"
	scripts/kconfig/merge_config.sh -m .config "$F" >/dev/null
	rm -f "$F"
	make -s ARCH=mips CROSS_COMPILE=mips-linux-musl- olddefconfig </dev/null >/dev/null
	make -j"$(nproc)" ARCH=mips CROSS_COMPILE=mips-linux-musl- vmlinux \
		> /x/kernel/logs-malta-build.log 2>&1 \
		|| { tail -n 30 /x/kernel/logs-malta-build.log; exit 1; }
	cp vmlinux "$VML"
fi

echo "=== boot under QEMU malta, 24Kc, headless (90 s soak)"
out=$(timeout 90 qemu-system-mips -M malta -cpu 24Kc -kernel "$VML" \
	-nic none -vga none \
	-append "console=ttyS0,115200 panic=10" -nographic -no-reboot 2>&1)
rc=$?

check "$out" "Linux version 6\.12\." "kernel boots"
check "$out" "VAJRA init starting" "vajra-init runs as PID 1"
check "$out" "hostname: vajra" "hostname set from /etc/vajra/hostname"
check "$out" "rc\.boot \(pid [0-9]+\) exited with status 0" "rc.boot ran to completion"
check "$out" "started console \(pid [0-9]+\)" "console shell service started"
check "$out" "~ # " "BusyBox shell prompt on the console"

if [ $rc -eq 124 ]; then
	echo "PASS kernel stayed up for the full 90 s soak"
else
	echo "FAIL qemu exited early (rc=$rc — panic or crash)"
	fail=1
fi

echo
[ $fail -eq 0 ] && echo "ALL PASS" || echo "SOME FAILED"
exit $fail'
