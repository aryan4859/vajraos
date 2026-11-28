# BusyBox config overrides, applied IN PLACE over defconfig by rootfs/build.sh.
# NOTE: BusyBox's kconfig (unlike Linux's) warns and IGNORES duplicate
# assignments, so these lines cannot be appended to .config — build.sh
# rewrites each symbol where defconfig put it, then asserts the result.
#
# One static binary; no libc files on flash.
CONFIG_STATIC=y
# CONFIG_PIE is not set
# Serial console only: ASCII.
# CONFIG_UNICODE_SUPPORT is not set
# CONFIG_UNICODE_USING_LOCALE is not set
# busybox tc still uses the CBQ UAPI that Linux 6.12 removed; traffic control
# is vajra-network's job, and tc is not needed on this router.
# CONFIG_TC is not set
# NOTE: CONFIG_LFS stays at defconfig (y). BusyBox's static assert
# sizeof(off_t)==sizeof(uoff_t) makes LFS=n a hard build error on 32-bit.
