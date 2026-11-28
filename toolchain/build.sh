#!/bin/bash
# VAJRA Phase 2 cross toolchain builder: binutils + GCC 14 + musl + Linux 6.12
# UAPI headers for mips-linux-musl. QCA9533 tuning: big-endian MIPS32r2, o32,
# soft-float (the 24Kc core has no FPU), default -march=24kc.
#
# Runs INSIDE the cross container; tests/toolchain/test-toolchain.sh starts it.
# All state lives in the /x volume, so an interrupted or failed build resumes:
#   /x/src      verified source tarballs     /x/logs    per-stage build logs
#   /x/build    per-stage trees (pruned)     /x/stamps  one .done file per stage
#   /x/cross    installed toolchain          /x/work    scratch
# Re-run to resume. Delete a stamp to rebuild that stage; docker volume rm
# vajra-cross starts over. VERBOSE=1 streams full output instead of a
# once-a-minute progress line.
set -euo pipefail
. /src/toolchain/versions.sh

X=${X:-/x}
CROSS=$X/cross
SYSROOT=$CROSS/$TARGET
JOBS=$(nproc)
mkdir -p "$X"/{src,build,logs,stamps,work} "$SYSROOT/usr"
# Stages look each other up by bare $TARGET- name (musl's configure searches
# $CROSS_COMPILE-gcc on PATH), so keep the installed tools reachable.
export PATH="$CROSS/bin:$PATH"

log() { echo "[$(date +%H:%M:%S)] $*"; }

# --- downloads -------------------------------------------------------------

fetch() { # file algo sha url... — verified download, kept in the volume
	local file=$1 algo=$2 sha=$3 url part="$X/src/$1.part" out="$X/src/$1"
	if [ -s "$out" ] && echo "$sha  $out" | "$algo"sum -c --status; then
		log "have   $file (verified)"
		return 0
	fi
	rm -f "$out" "$part"
	for url in "${@:4}"; do
		log "get    $url"
		wget -q --tries=2 --timeout=30 -O "$part" "$url" || { rm -f "$part"; continue; }
		if echo "$sha  $part" | "$algo"sum -c --status; then mv "$part" "$out"; return 0; fi
		rm -f "$part"
	done
	echo "FAIL: cannot download a checksum-valid $file"
	exit 2
}

verify_all() {
	fetch binutils-$BINUTILS_VER.tar.xz sha256 "$BINUTILS_SHA256" \
		"$BINUTILS_URL" \
		"https://mirrors.kernel.org/gnu/binutils/binutils-$BINUTILS_VER.tar.xz"
	fetch gcc-$GCC_VER.tar.xz sha512 "$GCC_SHA512" \
		"$GCC_URL" \
		"https://mirrors.kernel.org/gnu/gcc/gcc-$GCC_VER/gcc-$GCC_VER.tar.xz"
	fetch musl-$MUSL_VER.tar.gz sha256 "$MUSL_SHA256" "$MUSL_URL"
	fetch linux-$LINUX_VER.tar.xz sha256 "$LINUX_SHA256" \
		"$LINUX_URL" \
		"https://mirrors.edge.kernel.org/pub/linux/kernel/v6.x/linux-$LINUX_VER.tar.xz"
}

# --- stage runner ----------------------------------------------------------

stage() { # name — stamps, logs and prunes; keeps the tree on failure
	local name=$1 want="$1 $BINUTILS_VER $GCC_VER $MUSL_VER $LINUX_VER" rc pid start stamp
	start=$(date +%s); stamp="$X/stamps/$1.done"
	if [ -f "$stamp" ] && [ "$(cat "$stamp")" = "$want" ]; then
		log "skip   $name (stamp)"
		return 0
	fi
	rm -f "$stamp"
	log "start  $name ($(date)) — detail in $X/logs/$name.log"
	set +e
	if [ "${VERBOSE:-0}" = 1 ]; then
		( set -e; "build_$name" ) 2>&1 | tee "$X/logs/$name.log"; rc=${PIPESTATUS[0]}
	else
		( set -e; "build_$name" ) > "$X/logs/$name.log" 2>&1 &
		pid=$!
		while kill -0 $pid 2>/dev/null; do
			sleep 60
			printf '[%s] %-7s %s\n' "$(date +%H:%M:%S)" "$name" \
				"$(tail -n 1 "$X/logs/$name.log" 2>/dev/null | cut -c1-100)"
		done
		wait $pid; rc=$?
	fi
	set -e
	if [ $rc -ne 0 ]; then
		echo "FAIL: stage $name (rc=$rc). Build tree kept in $X/build. Inspect with:"
		echo "      toolchain/run-cross.sh tail -n 80 /x/logs/$name.log"
		exit $rc
	fi
	rm -rf "$X/build/"*   # disk is tight: sources re-extract from the tarballs
	echo "$want" > "$stamp"
	log "done   $name ($(( $(date +%s) - start )) s)"
}

# Shared configure flags: target, install prefix, sysroot, QCA9533 tuning.
COMMON="--target=$TARGET --prefix=$CROSS --with-sysroot=$SYSROOT \
	--with-arch=24kc --with-float=soft --with-endian=big --with-abi=32 \
	--disable-nls --with-system-zlib"

# --- stages ---------------------------------------------------------------

build_binutils() {
	rm -rf "$X/build/bin"; mkdir -p "$X/build/bin/src" "$X/build/bin/out"
	tar -C "$X/build/bin/src" --strip-components=1 -xf "$X/src/binutils-$BINUTILS_VER.tar.xz"
	cd "$X/build/bin/out"
	../src/configure $COMMON --disable-werror --disable-gprofng
	make -j$JOBS
	make install-strip
	for t in ld as ar ranlib strip; do test -x "$CROSS/bin/$TARGET-$t" || return 1; done
}

build_gcc1() {
	rm -rf "$X/build/gcc1"; mkdir -p "$X/build/gcc1/src" "$X/build/gcc1/out"
	tar -C "$X/build/gcc1/src" --strip-components=1 -xf "$X/src/gcc-$GCC_VER.tar.xz"
	cd "$X/build/gcc1/out"
	# Bare bootstrap compiler: no libc exists yet. --with-newlib keeps libgcc
	# free of libc dependencies; that is enough to build musl itself.
	../src/configure $COMMON --enable-languages=c \
		--without-headers --with-newlib --disable-shared --disable-threads \
		--disable-decimal-float --disable-libgomp --disable-libsanitizer \
		--disable-libssp --disable-libquadmath --disable-libatomic
	make -j$JOBS
	make install
	test -x "$CROSS/bin/$TARGET-gcc" || return 1
	# Freestanding smoke compile: no libc exists yet, -c only.
	echo 'int vajra_smoke(void){return 42;}' > "$X/work/smoke.c"
	"$CROSS/bin/$TARGET-gcc" -c "$X/work/smoke.c" -o "$X/work/smoke.o" || return 1
}

build_musl() {
	rm -rf "$X/build/musl"; mkdir -p "$X/build/musl/src"
	tar -C "$X/build/musl/src" --strip-components=1 -xf "$X/src/musl-$MUSL_VER.tar.gz"
	cd "$X/build/musl/src"
	# --prefix=/usr + DESTDIR puts headers and libc exactly where the sysroot
	# expects them ($SYSROOT/usr/include, $SYSROOT/usr/lib).
	CROSS_COMPILE=$TARGET- ./configure --prefix=/usr
	make -j$JOBS
	make DESTDIR=$SYSROOT install
	test -f "$SYSROOT/usr/lib/libc.a" || return 1
	test -f "$SYSROOT/usr/lib/crt1.o" || return 1
	test -f "$SYSROOT/usr/include/stdio.h" || return 1
}

build_headers() {
	rm -rf "$X/build/linux"; mkdir -p "$X/build/linux/src"
	tar -C "$X/build/linux/src" --strip-components=1 -xf "$X/src/linux-$LINUX_VER.tar.xz"
	cd "$X/build/linux/src"
	# Sanitized kernel UAPI headers (asm/mips) for userland: rtnetlink etc.
	make -j$JOBS ARCH=mips headers_install INSTALL_HDR_PATH=$SYSROOT/usr
	# linux/if_link.h is what vajra-network builds against; asm/sgidefs.h
	# proves the mips arch was installed (it does not exist on x86).
	test -f "$SYSROOT/usr/include/linux/if_link.h" || return 1
	test -f "$SYSROOT/usr/include/asm/sgidefs.h" || return 1
}

build_gcc2() {
	rm -rf "$X/build/gcc2"; mkdir -p "$X/build/gcc2/src" "$X/build/gcc2/out"
	tar -C "$X/build/gcc2/src" --strip-components=1 -xf "$X/src/gcc-$GCC_VER.tar.xz"
	cd "$X/build/gcc2/out"
	# The real compiler against the musl sysroot. C only: VAJRA modules are C.
	# --with-build-sysroot: our sysroot is exactly $prefix/$target, so configure
	# bakes a relocatable sysroot into the compiler; the build-tree xgcc then
	# resolves it inside the build dir and target libgcc misses musl's headers.
	# Pin the build-phase sysroot to the real one; --with-sysroot governs the
	# installed compiler.
	../src/configure $COMMON --enable-languages=c \
		--with-build-sysroot=$SYSROOT \
		--disable-libsanitizer --disable-libquadmath
	make -j$JOBS
	make install
	# Full static link against the sysroot (libc + crt), no emulation here:
	# the selftest stage runs it under qemu.
	echo 'int main(void){return 42;}' > "$X/work/smoke2.c"
	"$CROSS/bin/$TARGET-gcc" -static -o "$X/work/smoke2" "$X/work/smoke2.c" || return 1
}

build_selftest() {
	cp /src/tests/toolchain/hello.c "$X/work/"
	cd "$X/work"
	$CROSS/bin/$TARGET-gcc -Os -static -o hello hello.c
	file hello | grep -q 'ELF 32-bit MSB.*MIPS.*statically linked' \
		|| { file hello; return 1; }
	readelf -A hello | grep -q 'Soft float' \
		|| { echo "unexpected float ABI:"; readelf -A hello | grep ABI_FP; return 1; }
	qemu-mips -cpu 24Kc ./hello
}

# --- main ------------------------------------------------------------------

log "VAJRA toolchain build: $TARGET, $JOBS cpus, $(df -h "$X" | awk 'NR==2{print $4}') free"
# A GCC stage peaks near 3 GB next to the installed toolchain.
avail=$(df -P "$X" | awk 'NR==2{print $4}')
if [ "$avail" -lt 3000000 ]; then
	echo "FAIL: only $((avail / 1024)) MB free in the Docker volume."
	echo "      DEVELOPMENT.md: move Docker's disk image to D: first."
	exit 2
fi
verify_all
stage binutils
stage gcc1
stage musl
stage headers
stage gcc2
stage selftest
log "toolchain ready: $CROSS/bin/$TARGET-gcc"
