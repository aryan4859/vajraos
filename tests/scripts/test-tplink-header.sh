#!/bin/bash
# Tests scripts/tplink-header.py against TP-Link's genuine TL-WR740N v6 stock
# firmware (pinned download, same zip as tests/packaging/test-fw.sh).
# Expected values are the verified Phase 1 facts (docs/PHASE1_FEASIBILITY.md §5):
# hardware ID 0x07400006 rev 1; the outer "up_boot" image embeds U-Boot with
# boot_len 0xc445; the inner recovery image is exactly the 0x3c0000 byte budget
# with no boot region, an LZMA kernel and a squashfs rootfs.
# Usage (from repo root, needs Docker): tests/scripts/test-tplink-header.sh
set -uo pipefail
export MSYS_NO_PATHCONV=1
ROOT=$(cd "$(dirname "$0")/../.." && { pwd -W 2>/dev/null || pwd; })   # pwd -W: D:/... form for Docker on Windows
IMG=vajra-dev:24.04

docker build -q -t $IMG -f "$ROOT/toolchain/dev.Dockerfile" "$ROOT/toolchain" >/dev/null || exit 1
exec docker run --rm -v "$ROOT:/src" -w /src $IMG bash -uo pipefail -c '
fail=0
check() { if grep -qE "$2" <<<"$1"; then echo "PASS $3"; else echo "FAIL $3 (missing: $2)"; fail=1; fi; }

# Stock firmware (official TP-Link download, pinned by sha256).
ZIP=output/dl/TL-WR740N_V6_180328.zip
mkdir -p output/dl
[ -f "$ZIP" ] || wget -q -O "$ZIP" https://static.tp-link.com/2019/201905/20190517/TL-WR740N_V6_180328.zip
echo "8983e220a985ea2f7d67496e9b8fcd66011c37472f5e37c1b7c98a3211f30e71  $ZIP" | sha256sum -c --quiet - \
	|| { echo "FAIL stock zip checksum"; exit 1; }
T=$(mktemp -d)
unzip -q -o "$ZIP" "*.bin" -d "$T/stock"
STOCK=$(ls "$T"/stock/*.bin)

# 1. Outer "up_boot" image: the bootloader-carrying one (hazard in docs/RECOVERY.md).
out=$(python3 scripts/tplink-header.py "$STOCK")
check "$out" "hw_id=0x07400006 hw_rev=0x1" "outer: hardware ID 0x07400006 rev 1"
check "$out" "boot ofs=0x0 len=0xc445" "outer: embedded U-Boot (boot_len 0xc445)"
check "$out" "size=4063744" "outer: file size 4063744"

# 2. Inner image (what stock TFTP recovery writes): no boot region, LZMA kernel,
#    squashfs rootfs, exactly the VAJRA image budget.
dd if="$STOCK" of="$T/inner.bin" bs=512 skip=$((0x20200 / 512)) count=$((0x3c0000 / 512)) status=none
out=$(python3 scripts/tplink-header.py "$T/inner.bin")
check "$out" "fw_length=0x3c0000" "inner: exactly the 0x3c0000 image budget"
check "$out" "boot ofs=0x0 len=0x0" "inner: no bootloader (recovery never touches U-Boot)"
check "$out" "kernel_la=0x80002000" "inner: stock kernel load address"
check "$out" "kernel start: 5d000000" "inner: LZMA kernel (magic 5d)"
check "$out" "rootfs magic: b.hsqs." "inner: squashfs rootfs"

rm -rf "$T"
[ $fail -eq 0 ] && echo "ALL PASS" || echo "SOME FAILED"
exit $fail'
