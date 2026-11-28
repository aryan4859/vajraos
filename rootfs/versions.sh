# Pinned userland source for the VAJRA root filesystem (Phase 3).
# Checksum from the Spack package recipe for the 1.38.0 tarball; the build
# verifies it again at download time over https and fails loudly on mismatch.
# BusyBox is GPL-2.0 — its LICENSE file governs the binary we ship of it.
BUSYBOX_VER=1.38.0
BUSYBOX_SHA256=34f9ea6ff8636f2c9241153b9114eefa9e65674a45318ae1ef95bb5f31c53bb2
BUSYBOX_URL=https://busybox.net/downloads/busybox-$BUSYBOX_VER.tar.bz2
