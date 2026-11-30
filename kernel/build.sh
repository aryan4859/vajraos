#!/bin/bash
# VAJRA Phase 4 kernel builder: Linux 6.12 LTS (mainline, pinned in
# toolchain/versions.sh) + the VAJRA device tree + the console-first config
# for the TL-WR740N v6. Runs inside the cross container:
#
#   toolchain/run-cross.sh bash /src/kernel/build.sh                     # flash kernel
#   toolchain/run-cross.sh bash /src/kernel/build.sh ROOTFS_DIR=/x/kernel/rootfs
#                                                                         # + initramfs (Phase 5 RAM boot)
#
# Artifacts land in /x/kernel/out (volume vajra-cross):
#   kernel.lzma      LZMA-compressed vmlinux.bin + appended DTB — the payload
#                    vajra-fw puts in the TP-Link image, and what U-Boot
#                    tftpboots for the RAM-only first boot.
#   vmlinux          ELF, for QEMU malta and symbolized debugging.
#   *.dtb            the compiled device tree.
# Sources re-extract from the verified tarball, so re-running is always clean.
set -euo pipefail
. /src/toolchain/versions.sh

X=${X:-/x}
K=$X/kernel
OUT=$K/out
JOBS=$(nproc)
arg=${1-}                                  # first argument (empty when absent, for set -u)
ROOTFS_DIR=${ROOTFS_DIR:-${arg#ROOTFS_DIR=}}   # env var, plain arg, or NAME=VALUE arg
INITRAMFS_SUFFIX=""
if [ -n "$ROOTFS_DIR" ]; then INITRAMFS_SUFFIX="-initramfs"; fi
DTB_NAME=qca9533_tl_wr740n_v6
mkdir -p "$K/src" "$K/out" "$K/logs"

log() { echo "[$(date +%H:%M:%S)] $*"; }

# --- verified source (the toolchain build downloaded it already) ---
TARBALL=$X/src/linux-$LINUX_VER.tar.xz
[ -f "$TARBALL" ] || { echo "FAIL: $TARBALL missing — run tests/toolchain/test-toolchain.sh first"; exit 2; }
echo "$LINUX_SHA256  $TARBALL" | sha256sum -c --status || { echo "FAIL: kernel tarball checksum"; exit 2; }
rm -rf "$K/src"/*
log "extract linux-$LINUX_VER"
tar -C "$K/src" --strip-components=1 -xf "$TARBALL"
cd "$K/src"

# --- VAJRA device tree: copy in and register the dtb ---
cp /src/kernel/dts/*.dts /src/kernel/dts/*.dtsi arch/mips/boot/dts/qca/
grep -q "$DTB_NAME" arch/mips/boot/dts/qca/Makefile \
	|| printf 'dtb-$(CONFIG_ATH79)\t\t\t+= %s.dtb\n' "$DTB_NAME" >> arch/mips/boot/dts/qca/Makefile

# --- config: base defconfig + VAJRA fragments ---
log "configure"
make -s ARCH=mips CROSS_COMPILE=$TARGET- ath79_defconfig
FRAG=$(mktemp)
cat /src/kernel/config/vajra-wr740n-v6.config > "$FRAG"
if [ -n "$ROOTFS_DIR" ]; then
	[ -d "$ROOTFS_DIR" ] || { echo "FAIL: ROOTFS_DIR=$ROOTFS_DIR does not exist (run rootfs/build.sh first)"; exit 2; }
	cat /src/kernel/config/vajra-initramfs.config >> "$FRAG"
	echo "CONFIG_INITRAMFS_SOURCE=\"$ROOTFS_DIR\"" >> "$FRAG"
	log "initramfs mode: $ROOTFS_DIR"
fi
scripts/kconfig/merge_config.sh -m .config "$FRAG" >/dev/null
rm -f "$FRAG"
# CROSS_COMPILE so the Makefile's cc-option probes use the real compiler,
# not the host gcc (they fail noisily against x86 gcc with MIPS flags).
make -s ARCH=mips CROSS_COMPILE=$TARGET- olddefconfig
# A silently-ignored fragment line is a silently wrong kernel: assert the
# resolved values.
grep -q "^CONFIG_MIPS_RAW_APPENDED_DTB=y" .config || { echo "FAIL: MIPS_RAW_APPENDED_DTB missing"; grep -n "APPENDED" .config; exit 2; }
grep -q "^# CONFIG_NET is not set" .config || { echo "FAIL: CONFIG_NET unexpectedly on"; exit 2; }
grep -q "^CONFIG_SQUASHFS=y" .config || { echo "FAIL: SQUASHFS missing"; exit 2; }
grep -q "^CONFIG_DEVTMPFS=y" .config || { echo "FAIL: DEVTMPFS missing"; exit 2; }
if [ -n "$ROOTFS_DIR" ]; then
	grep -q "^CONFIG_INITRAMFS_SOURCE=\"$ROOTFS_DIR\"$" .config \
		|| { echo "FAIL: INITRAMFS_SOURCE did not resolve"; grep -n "INITRAMFS_SOURCE" .config; exit 2; }
fi

# --- build ---
log "build ($JOBS cpus)"
make -j$JOBS ARCH=mips CROSS_COMPILE=$TARGET- vmlinux dtbs > "$K/logs/build.log" 2>&1
tail -n 3 "$K/logs/build.log"
DTB=arch/mips/boot/dts/qca/$DTB_NAME.dtb
test -s "$DTB"

# --- image assembly: raw kernel + appended DTB, LZMA (the U-Boot flow) ---
log "assemble"
OBJFLAGS="--remove-section=.reginfo --remove-section=.mdebug --remove-section=.comment \
	--remove-section=.note --remove-section=.pdr --remove-section=.options \
	--remove-section=.MIPS.options"
$TARGET-objcopy -O binary $OBJFLAGS vmlinux "$OUT/vmlinux.bin"
cat "$OUT/vmlinux.bin" "$DTB" > "$OUT/vmlinux-dtb.bin"
xz --format=lzma -9e -c "$OUT/vmlinux-dtb.bin" > "$OUT/kernel$INITRAMFS_SUFFIX.lzma"
# Stock U-Boot's LZMA decoder takes its output bound from the 8-byte size
# field in the LZMA-alone header (offset 5). TP-Link's own kernel image
# carries the real size there; xz writes the unknown-size marker instead,
# which no stock image ever has. Patch in the true size — the compressed
# bytes and the end marker are untouched, and the stream still decodes
# identically (scripts/fix-lzma-size.py proves the same patch on the host).
usz=$(stat -c %s "$OUT/vmlinux-dtb.bin")
for i in 0 8 16 24 32 40 48 56; do printf "\\x$(printf %02x $(( (usz >> i) & 0xff )))"; done \
	| dd of="$OUT/kernel$INITRAMFS_SUFFIX.lzma" bs=1 seek=5 conv=notrunc status=none
[ "$(od -An -tu8 -j5 -N8 "$OUT/kernel$INITRAMFS_SUFFIX.lzma" | tr -d ' \n')" = "$usz" ] \
	|| { echo "FAIL: LZMA size field did not stick"; exit 2; }
cp "$DTB" "$OUT/"
cp vmlinux "$OUT/vmlinux$INITRAMFS_SUFFIX"

# --- report against the image budget ---
entry=$($TARGET-readelf -h vmlinux | awk '/Entry point/{print $4}')
kbin=$(stat -c %s "$OUT/vmlinux.bin")
dtbsz=$(stat -c %s "$DTB")
klz=$(stat -c %s "$OUT/kernel$INITRAMFS_SUFFIX.lzma")
budget=$((0x3c0000))
log "vmlinux.bin=$kbin  dtb=$dtbsz  kernel${INITRAMFS_SUFFIX}.lzma=$klz (budget $budget bytes for kernel+rootfs)"
[ "$klz" -gt $budget ] && { echo "FAIL: kernel.lzma exceeds the 0x3c0000 image budget"; exit 1; }
log "uncompressed kernel${INITRAMFS_SUFFIX}: $usz bytes at 0x80060000 -> ends 0x$(printf %x $((0x80060000 + usz))) (RAM-boot load address 0x80800000 must be above this)"
log "kernel entry: $entry (vajra-fw -E); rootfs offset 0x160000 per the device tree (kernel@dts)"
sha256sum "$OUT/kernel$INITRAMFS_SUFFIX.lzma"
log "artifacts in $OUT (volume vajra-cross)"
