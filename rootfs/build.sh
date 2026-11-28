#!/bin/bash
# VAJRA Phase 3 rootfs builder: BusyBox (pinned) + the vajra-core binaries
# (cross-built with the Phase 2 toolchain) + the repo rootfs tree, assembled
# into a staging directory. Runs inside the cross container:
#
#   toolchain/run-cross.sh bash /src/rootfs/build.sh
#
# Output (volume vajra-cross):
#   /x/kernel/rootfs          staging tree — usable directly as a kernel
#                             initramfs source (kernel/build.sh ROOTFS_DIR=...)
#   /x/kernel/rootfs.squashfs  squashfs payload for flash images
set -euo pipefail
. /src/toolchain/versions.sh
. /src/rootfs/versions.sh

X=${X:-/x}
R=$X/rootfs-build
STAGE=$X/kernel/rootfs
JOBS=$(nproc)
mkdir -p "$R/src" "$X/kernel"

log() { echo "[$(date +%H:%M:%S)] $*"; }

# --- verified source ---
BB=$X/src/busybox-$BUSYBOX_VER.tar.bz2
if [ ! -s "$BB" ] || ! echo "$BUSYBOX_SHA256  $BB" | sha256sum -c --status; then
	log "get    $BUSYBOX_URL"
	wget -q --tries=2 --timeout=30 -O "$BB.part" "$BUSYBOX_URL"
	echo "$BUSYBOX_SHA256  $BB.part" | sha256sum -c --status \
		|| { echo "FAIL: busybox checksum"; exit 2; }
	mv "$BB.part" "$BB"
else
	log "have   busybox-$BUSYBOX_VER.tar.bz2 (verified)"
fi

# --- busybox ---
log "build busybox $BUSYBOX_VER"
rm -rf "$R/busybox"; mkdir -p "$R/busybox"
tar -C "$R/busybox" --strip-components=1 -xf "$BB"
cd "$R/busybox"
make -s ARCH=mips CROSS_COMPILE=$TARGET- defconfig </dev/null >/dev/null
# Apply the fragment IN PLACE: BusyBox's kconfig warns and ignores duplicate
# assignments (unlike Linux's), so append+oldconfig cannot resolve a fragment.
# Each symbol is rewritten where defconfig put it; one absent from defconfig
# is appended fresh, which is not a duplicate. oldconfig then only closes
# dependent symbols.
while IFS='=' read -r key val; do
	sym=${key#CONFIG_}
	sed -i -e "s/^# CONFIG_$sym is not set\$/CONFIG_$sym=$val/" \
	       -e "s/^CONFIG_$sym=.*\$/CONFIG_$sym=$val/" .config
	grep -q "^CONFIG_$sym=$val\$" .config || echo "CONFIG_$sym=$val" >> .config
done < <(grep -E "^CONFIG_[A-Z0-9_]+=" /src/rootfs/busybox.config.frag)
while read -r sym; do
	sed -i -e "s/^CONFIG_$sym=y\$/# CONFIG_$sym is not set/" \
	       -e "s/^CONFIG_$sym=[^#]\+\$/# CONFIG_$sym is not set/" .config
	grep -q "^# CONFIG_$sym is not set\$" .config || echo "# CONFIG_$sym is not set" >> .config
done < <(grep -E "^# CONFIG_[A-Z0-9_]+ is not set$" /src/rootfs/busybox.config.frag \
	| sed "s/^# CONFIG_//; s/ is not set\$//")
# BusyBox's kconfig has no oldnoconfig target, and its defconfig/oldconfig
# walks print every prompt as defaults are applied — silence both; the
# assertions below are the real check.
make -s ARCH=mips CROSS_COMPILE=$TARGET- oldconfig </dev/null >/dev/null
# A silently-ignored config line is a silent rootfs bug: assert the resolved
# values.
grep -q "^CONFIG_STATIC=y" .config || { echo "FAIL: CONFIG_STATIC did not resolve"; exit 2; }
grep -q "^# CONFIG_TC is not set" .config || { echo "FAIL: CONFIG_TC still enabled"; exit 2; }
make -j$JOBS ARCH=mips CROSS_COMPILE=$TARGET-
log "busybox: $(stat -c %s busybox) bytes (static, mips BE, soft-float)"

# --- vajra-core (the PID 1 that everything supervises) ---
log "cross-build vajra-core"
make -s -C /src/modules/vajra-core clean all CC=$TARGET-gcc

# --- staging tree ---
log "stage rootfs"
rm -rf "$STAGE"
mkdir -p "$STAGE"
cp -a /src/rootfs/. "$STAGE/"
make -s ARCH=mips CROSS_COMPILE=$TARGET- CONFIG_PREFIX="$STAGE" install
mkdir -p "$STAGE/sbin" "$STAGE/usr/sbin" "$STAGE/dev" "$STAGE/proc" \
	"$STAGE/sys" "$STAGE/tmp" "$STAGE/root"
install -m755 /src/modules/vajra-core/vajra-init "$STAGE/sbin/vajra-init"
ln -sf vajra-init "$STAGE/sbin/init"      # flash boot: kernel runs /sbin/init
# The kernel's initramfs entrypoint is /init as a FILE. Remove any leftover
# directory of that name before linking (ln into an existing dir would
# otherwise create init/init and leave the entrypoint a directory).
rm -rf "$STAGE/init"
ln -sf sbin/init "$STAGE/init"             # initramfs boot: kernel runs /init
install -m755 /src/modules/vajra-core/vajra-config "$STAGE/usr/sbin/vajra-config"
chmod 755 "$STAGE/etc/vajra/rc.boot" "$STAGE/etc/vajra/rc.shutdown"
# Console and null for the kernel's initramfs stdio (devtmpfs replaces these
# once vajra-init mounts /dev).
rm -f "$STAGE/dev/console" "$STAGE/dev/null"
mknod -m600 "$STAGE/dev/console" c 5 1
mknod -m666 "$STAGE/dev/null" c 1 3

# --- squashfs payload (flash images) ---
log "squashfs"
rm -f "$X/kernel/rootfs.squashfs"
# No -be: squashfs-tools >= 4.4 always writes host-endian images; the Linux
# squashfs driver mounts either endianness (the superblock records it), the
# way OpenWrt builds LE images for BE MIPS targets.
mksquashfs "$STAGE" "$X/kernel/rootfs.squashfs" -noappend -no-exports \
	-no-xattrs -all-root -comp gzip -no-progress >/dev/null

log "rootfs: $(stat -c %s "$X/kernel/rootfs.squashfs") bytes squashfs, staging in $STAGE"
