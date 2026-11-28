#!/bin/bash
# check-image.sh <imagebuilder dir> <variant dir>
# Gate: both TP-Link images must exist, fit IMAGE_SIZE, and carry the expected header.
set -uo pipefail
IB=$1; V=$2; . /vajra/upstream.lock
BIN="$V/bin"; LIMIT=$((IMAGE_SIZE_KIB * 1024)); fail=0
want_hwid=$(printf '%08x' 0x07400006)

ls -la "$BIN" > "$V/inventory.txt" 2>&1
( cd "$BIN" 2>/dev/null && sha256sum * ) > "$V/sha256sums.txt"

for kind in factory sysupgrade; do
  f="$BIN/openwrt-19.07.10-$TARGET-$SUBTARGET-$PROFILE-squashfs-$kind.bin"
  if [ ! -f "$f" ]; then echo "FAIL $kind: image not produced"; fail=1; continue; fi
  sz=$(stat -c %s "$f")
  [ "$sz" -le "$LIMIT" ] && echo "OK   $kind: $sz B <= $LIMIT B (free $((LIMIT - sz)) B)" \
                         || { echo "FAIL $kind: $sz B > $LIMIT B"; fail=1; }
  # TP-Link v1 header: hw_id is the big-endian u32 at offset 0x40.
  hwid=$(od -An -tx1 -j 0x40 -N4 "$f" | tr -d ' \n')
  [ "$hwid" = "$want_hwid" ] && echo "OK   $kind: header hw_id 0x$hwid" \
                             || { echo "FAIL $kind: header hw_id 0x$hwid != 0x$want_hwid"; fail=1; }
  "$IB/staging_dir/host/bin/mktplinkfw" -i "$f" > "$V/header-$kind.txt" 2>&1 || true
done

# Size breakdown from the build log (kernel/rootfs as produced by upstream rules).
grep -E "too big|exceeds|is too large" "$V/build.log" > "$V/size-errors.txt" || true
cp "$BIN"/*.manifest "$V/" 2>/dev/null || true
exit $fail
