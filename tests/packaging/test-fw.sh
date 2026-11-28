#!/bin/bash
# Tests vajra-fw against TP-Link's genuine TL-WR740N v6 firmware and synthetic images.
# Usage (from repo root, needs Docker): tests/packaging/test-fw.sh
set -uo pipefail
export MSYS_NO_PATHCONV=1
ROOT=$(cd "$(dirname "$0")/../.." && { pwd -W 2>/dev/null || pwd; })
IMG=vajra-dev:24.04

docker build -q -t $IMG -f "$ROOT/toolchain/dev.Dockerfile" "$ROOT/toolchain" >/dev/null || exit 1
exec docker run --rm -v "$ROOT:/src" -w /src $IMG bash -uo pipefail -c '
fail=0
pass() { echo "PASS $1"; }
bad()  { echo "FAIL $1"; fail=1; }
T=$(mktemp -d)
make -s -C packaging clean all || { echo "FAIL build"; exit 1; }
FW=packaging/vajra-fw

packaging/md5_test && pass "md5 RFC 1321 vectors" || bad "md5 vectors"

# Stock firmware (official TP-Link download, pinned by sha256).
ZIP=output/dl/TL-WR740N_V6_180328.zip
mkdir -p output/dl
[ -f "$ZIP" ] || wget -q -O "$ZIP" https://static.tp-link.com/2019/201905/20190517/TL-WR740N_V6_180328.zip
echo "8983e220a985ea2f7d67496e9b8fcd66011c37472f5e37c1b7c98a3211f30e71  $ZIP" | sha256sum -c --quiet - || { echo "FAIL stock zip checksum"; exit 1; }
unzip -q -o "$ZIP" "*.bin" -d $T/stock
STOCK=$(ls $T/stock/*.bin)

# 1. Outer "up_boot" image: MD5 (boot salt) must verify, but it must be rejected for carrying a bootloader.
out=$($FW verify "$STOCK"); rc=$?
grep -q "\[ OK \] header MD5" <<<"$out" && pass "stock up_boot image: MD5 verifies (bootloader salt)" || bad "stock outer MD5: $out"
grep -q "\[FAIL\] no embedded bootloader" <<<"$out" && [ $rc -ne 0 ] && pass "stock up_boot image rejected: contains bootloader" || bad "stock outer not rejected"

# 2. Inner firmware image (what the recovery path writes): must pass every check.
dd if="$STOCK" of=$T/inner.bin bs=512 skip=$((0x20200 / 512)) count=$((0x3c0000 / 512)) status=none
out=$($FW verify $T/inner.bin); rc=$?
[ $rc -eq 0 ] && pass "stock inner image passes all checks (normal salt)" || bad "stock inner: $out"

# 3. Build a synthetic VAJRA image and verify it.
head -c 400000 /dev/urandom | xz --format=lzma -0 > $T/k.lzma
head -c 1500000 /dev/urandom > $T/rootfs
$FW build -k $T/k.lzma -r $T/rootfs -R 0x100000 -E 0x80060010 -V 0.1 -o $T/vajra.bin >/dev/null && \
	$FW verify $T/vajra.bin >/dev/null && pass "build + verify synthetic image" || bad "build synthetic"
[ "$(stat -c %s $T/vajra.bin)" -eq $((0x3c0000)) ] && pass "image padded to exactly 0x3c0000" || bad "image size"
[ "$(od -An -tx1 -j $((0x100000 + 1500000)) -N1 $T/vajra.bin | tr -d " ")" = ff ] && pass "padding is 0xff (erased flash)" || bad "padding"

# 4. Corruption is detected.
cp $T/vajra.bin $T/corrupt.bin
printf "\x00" | dd of=$T/corrupt.bin bs=1 seek=$((0x200000)) conv=notrunc status=none
out=$($FW verify $T/corrupt.bin)   # exits 1 by design; capture instead of piping (pipefail)
grep -q "\[FAIL\] header MD5" <<<"$out" && pass "single-byte corruption detected" || bad "corruption missed"

# 5. Unsafe builds are refused.
refuse() { if $FW build "${@:2}" -o $T/x.bin >/dev/null 2>&1; then bad "$1 accepted"; else pass "refuses: $1"; fi; [ ! -e $T/x.bin ] || { bad "$1 left output"; rm -f $T/x.bin; }; }
head -c $((0x3c0000 - 0x100000 + 1)) /dev/urandom > $T/big   # one byte past the limit
refuse "image over 0x3c0000"          -k $T/k.lzma -r $T/big -R 0x100000 -E 0x80060000
refuse "unaligned rootfs offset"      -k $T/k.lzma -r $T/rootfs -R 0x100100 -E 0x80060000
refuse "kernel overlapping rootfs"    -k $T/k.lzma -r $T/rootfs -R 0x50000 -E 0x80060000
refuse "uncompressed kernel"          -k $T/rootfs -r $T/rootfs -R 0x200000 -E 0x80060000
refuse "missing entry point"          -k $T/k.lzma -r $T/rootfs -R 0x100000

rm -rf $T
[ $fail -eq 0 ] && echo "ALL PASS" || echo "SOME FAILED"
exit $fail'
