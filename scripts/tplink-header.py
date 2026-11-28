#!/usr/bin/env python3
# Read-only parser for TP-Link v1 firmware headers (layout documented in docs/PHASE1_FEASIBILITY.md section 5).
# Usage: tplink-header.py <image.bin> [...]
import struct, sys, hashlib
# TP-Link v1 header layout per mktplinkfw.c struct fw_header (big-endian).
for p in sys.argv[1:]:
    d = open(p, 'rb').read()
    ver, = struct.unpack('>I', d[0:4]); vendor = d[4:28].split(b'\0')[0]; fwv = d[28:64].split(b'\0')[0]
    hw_id, hw_rev, region = struct.unpack('>III', d[64:76])
    o = 76 + 16 + 4 + 16 + 4
    la, ep, fwlen, kofs, klen, rofs, rlen, bofs, blen = struct.unpack('>9I', d[o:o+36])
    vh, vm, vl = struct.unpack('>3H', d[o+36:o+42])
    print(f"== {p.split('/')[-1]}  size={len(d)} sha256={hashlib.sha256(d).hexdigest()}")
    print(f" header_ver=0x{ver:08x} vendor={vendor!r} fw_version={fwv!r}")
    print(f" hw_id=0x{hw_id:08x} hw_rev=0x{hw_rev:x} region=0x{region:x} ver={vh}.{vm}.{vl}")
    print(f" kernel_la=0x{la:08x} kernel_ep=0x{ep:08x} fw_length=0x{fwlen:x}")
    print(f" kernel ofs=0x{kofs:x} len=0x{klen:x} | rootfs ofs=0x{rofs:x} len=0x{rlen:x} | boot ofs=0x{bofs:x} len=0x{blen:x}")
    print(f" first 4 bytes after 0x200 header: {d[0x200:0x204].hex()}  kernel start: {d[kofs:kofs+4].hex() if kofs else '-'}  rootfs magic: {d[rofs:rofs+4]!r}")
