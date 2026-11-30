#!/usr/bin/env python3
"""Set the uncompressed-size field in an LZMA-alone (.lzma) stream header.

Why this exists: stock TP-Link U-Boot LZMA-decompresses the kernel using the
8-byte little-endian size field at offset 5 of the LZMA-alone header. TP-Link's
own images carry the real uncompressed size (verified: the stock WR740N v6
inner kernel says 0x2612f8). `xz --format=lzma` — used by kernel/build.sh —
always writes the unknown-size marker 0xFFFFFFFFFFFFFFFF instead, which the
stock decoder may reject or mis-decode. This tool patches the field to the
true size; the compressed bytes are untouched and the stream still decodes
byte-identically (verified for both VAJRA kernels and asserted on every run).

Usage:
  fix-lzma-size.py FILE [SIZE]     SIZE omitted -> measured by decompressing
The file is patched in place. Fails (exit 1) if the stream does not decode,
or if a given SIZE does not match the measured size.
"""
import lzma
import struct
import sys

UNKNOWN = 0xFFFFFFFFFFFFFFFF


def main() -> int:
    if len(sys.argv) not in (2, 3):
        print(__doc__.strip(), file=sys.stderr)
        return 2
    path = sys.argv[1]
    data = open(path, "rb").read()
    if len(data) < 13:
        print(f"FAIL {path}: shorter than an LZMA-alone header", file=sys.stderr)
        return 1
    try:
        orig = lzma.decompress(data)
    except lzma.LZMAError as e:
        print(f"FAIL {path}: not a decodable LZMA-alone stream ({e})", file=sys.stderr)
        return 1
    actual = len(orig)
    want = actual if len(sys.argv) == 2 else int(sys.argv[2], 0)
    if want != actual:
        print(f"FAIL {path}: given size {want} != measured {actual}", file=sys.stderr)
        return 1
    patched = data[:5] + struct.pack("<Q", want) + data[13:]
    back = lzma.decompress(patched)  # assert the patch keeps it decodable
    if back != orig:
        print(f"FAIL {path}: patched stream does not decode identically", file=sys.stderr)
        return 1
    open(path, "wb").write(patched)
    prev = struct.unpack("<Q", data[5:13])[0]
    note = "unknown-size marker" if prev == UNKNOWN else f"0x{prev:x}"
    print(f"{path}: LZMA size field {note} -> 0x{want:x} ({want} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
