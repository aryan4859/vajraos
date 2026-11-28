# Pinned sources for the VAJRA cross toolchain (Phase 2). Sourced by build.sh.
# Every download is verified against these checksums; never build from an unverified
# tarball. Checksum sources:
#   binutils  official release announcement, sourceware binutils list, 2026-07-26
#   gcc       sha512.sum in the official release dir, cross-checked against Gentoo's Manifest
#   musl      musl.libc.org release listing (tarball is GPG-signed upstream)
#   linux     cdn.kernel.org/pub/linux/kernel/v6.x/sha256sums.asc

TARGET=mips-linux-musl   # QCA9533: MIPS32r2, big-endian, o32, soft-float, 24Kc

BINUTILS_VER=2.47
BINUTILS_SHA256=154ab23b60070e8f27013c22977f1129425d67d1e8acd6e13010e617811e4cff

GCC_VER=14.4.0
GCC_SHA512=725ed8bdd43ef1726ffe8b5e8615a13e247fac9575b7626ae013a2975d000ea213212dc414b2f2631ac4785c1c8beca85555222faf9904d3b2fa6a3807a83a15

MUSL_VER=1.2.6
MUSL_SHA256=d585fd3b613c66151fc3249e8ed44f77020cb5e6c1e635a616d3f9f82460512a

LINUX_VER=6.12.119
LINUX_SHA256=143b287965acb9e270095b95894e59e2eba306d7e1f6b260d4ba74fca70c0333

# Primary URL first; mirrors.kernel.org is the fallback for GNU and kernel tarballs.
BINUTILS_URL=https://ftp.gnu.org/gnu/binutils/binutils-$BINUTILS_VER.tar.xz
GCC_URL=https://ftp.gnu.org/gnu/gcc/gcc-$GCC_VER/gcc-$GCC_VER.tar.xz
MUSL_URL=https://musl.libc.org/releases/musl-$MUSL_VER.tar.gz
LINUX_URL=https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-$LINUX_VER.tar.xz
