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
grep -q "kind: flash" <<<"$out" && pass "stock inner image classified as flash" || bad "stock inner kind"

# 3. Synthetic kernel: LZMA-alone with the real uncompressed size in the header
# (kernel/build.sh patches the same field; stock U-Boot reads it, and TP-Link
# ships real sizes — our streams must match that). raw.lzma stays unfixed.
head -c 400000 /dev/urandom | xz --format=lzma -0 > $T/raw.lzma
cp $T/raw.lzma $T/k.lzma
python3 scripts/fix-lzma-size.py $T/k.lzma >/dev/null 2>&1 && pass "synthetic kernel LZMA size fixed" || bad "fix-lzma-size"
head -c 1500000 /dev/urandom > $T/rootfs
$FW build -k $T/k.lzma -r $T/rootfs -R 0x100000 -E 0x80060010 -V 0.1 -o $T/vajra.bin >/dev/null && \
	$FW verify $T/vajra.bin >/dev/null && pass "build + verify synthetic flash image" || bad "build synthetic"
[ "$(stat -c %s $T/vajra.bin)" -eq $((0x3c0000)) ] && pass "flash image padded to exactly 0x3c0000" || bad "flash image size"
[ "$(od -An -tx1 -j $((0x100000 + 1500000)) -N1 $T/vajra.bin | tr -d " ")" = ff ] && pass "padding is 0xff (erased flash)" || bad "padding"

# 4. RAM-boot image (Phase 5 serial first boot): kernel only, no padding.
$FW ramboot -k $T/k.lzma -E 0x80060010 -V 0.1 -o $T/ram.bin >/dev/null && pass "build synthetic ramboot image" || bad "ramboot build"
klen=$(stat -c %s $T/k.lzma)
[ "$(stat -c %s $T/ram.bin)" -eq $((0x200 + klen)) ] && pass "ramboot image ends after the kernel (no padding)" || bad "ramboot size"
out=$($FW verify $T/ram.bin); rc=$?
[ $rc -eq 0 ] && grep -q "kind: RAM-boot" <<<"$out" && pass "ramboot image verifies as RAM-boot" || bad "ramboot verify: $out"

# 5. Corruption is detected.
cp $T/vajra.bin $T/corrupt.bin
printf "\x00" | dd of=$T/corrupt.bin bs=1 seek=$((0x200000)) conv=notrunc status=none
out=$($FW verify $T/corrupt.bin)   # exits 1 by design; capture instead of piping (pipefail)
grep -q "\[FAIL\] header MD5" <<<"$out" && pass "single-byte corruption detected" || bad "corruption missed"

# 6. Unsafe builds are refused.
refuse() { local sub=$1 name=$2; shift 2; if $FW $sub "$@" -o $T/x.bin >/dev/null 2>&1; then bad "$name accepted"; else pass "refuses: $name"; fi; [ ! -e $T/x.bin ] || { bad "$name left output"; rm -f $T/x.bin; }; }
head -c $((0x3c0000 - 0x100000 + 1)) /dev/urandom > $T/big   # one byte past the limit
refuse build "image over 0x3c0000"       -k $T/k.lzma -r $T/big -R 0x100000 -E 0x80060000
refuse build "unaligned rootfs offset"   -k $T/k.lzma -r $T/rootfs -R 0x100100 -E 0x80060000
refuse build "kernel overlapping rootfs" -k $T/k.lzma -r $T/rootfs -R 0x50000  -E 0x80060000
refuse build "uncompressed kernel"      -k $T/rootfs -r $T/rootfs -R 0x200000 -E 0x80060000
refuse build "unknown LZMA size"        -k $T/raw.lzma -r $T/rootfs -R 0x100000 -E 0x80060000
refuse build "missing entry point"      -k $T/k.lzma -r $T/rootfs -R 0x100000
refuse ramboot "missing entry point"    -k $T/k.lzma
refuse ramboot "unknown LZMA size"      -k $T/raw.lzma -E 0x80060000
head -c 8000000 /dev/zero | xz --format=lzma -0 > $T/huge.lzma
python3 scripts/fix-lzma-size.py $T/huge.lzma >/dev/null 2>&1   # 8 MB decompressed, compresses tiny
refuse ramboot "kernel overlapping the RAM image" -k $T/huge.lzma -E 0x80060000

rm -rf $T
[ $fail -eq 0 ] && echo "ALL PASS" || echo "SOME FAILED"
exit $fail'
