#!/bin/bash
# Build unmodified upstream images with the verified 19.07.10 Image Builder.
# Run inside the vajra-build container with the repo mounted at /vajra:
#   docker run --rm -v D:/vajraos:/vajra vajra-build:1907 /vajra/scripts/build-ib.sh
set -euo pipefail
R=/vajra; . "$R/upstream.lock"
OUT="$R/output/build"; DL="$R/output/dl"; TB="$DL/$(basename "$IB_URL")"
mkdir -p "$OUT" "$DL"

[ -f "$TB" ] || { wget -q -O "$TB.part" "$IB_URL"; mv "$TB.part" "$TB"; }
echo "$IB_SHA256  $TB" | sha256sum -c - | tee "$OUT/ib-sha256-check.txt"

# Extract on the container's Linux filesystem (NTFS bind mounts break case/symlinks).
IB="$HOME/ib"; rm -rf "$IB"; mkdir -p "$IB"; tar -xJf "$TB" -C "$IB" --strip-components=1

{ echo "date: $(date -u +%FT%TZ)"; echo "ib: $(basename "$TB")"
  echo "revision: $(grep -o 'r[0-9]*-[0-9a-f]*' "$IB/include/version.mk" "$IB/.config" 2>/dev/null | head -1)"
  gcc --version | head -1; make --version | head -1; python2 --version 2>&1; python3 --version; uname -srm
  echo "image: vajra-build:1907 (build/Dockerfile, base ubuntu:18.04 pinned by digest)"
} > "$OUT/host-tools.txt"

grep -v '^\s*#' "$R/config/variants.txt" | grep '|' | while IFS='|' read -r name delta; do
  name=$(echo $name); delta=$(echo $delta)
  V="$OUT/$name"; rm -rf "$V"; mkdir -p "$V"
  echo "== $name: PACKAGES='$delta'"
  # set +e: an oversized image is deleted by upstream's mktplinkfw rule, we report that below.
  set +e
  make -C "$IB" image PROFILE="$PROFILE" PACKAGES="$delta" BIN_DIR="$V/bin" V=s > "$V/build.log" 2>&1
  echo "make exit: $?" | tee "$V/result.txt"
  set -e
  "$R/scripts/check-image.sh" "$IB" "$V" | tee -a "$V/result.txt" || true
done
