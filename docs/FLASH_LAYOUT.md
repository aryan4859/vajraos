# Flash layout (4 MB SPI NOR)

| Region | Range | Size | Status | Rule |
|---|---|---|---|---|
| U-Boot (+ MAC at `0x1fc00`) | `0x000000–0x020000` | 128 KiB | Verified | **Never write** |
| Firmware image | `0x020000–0x3e0000` | 3840 KiB (`0x3c0000`) | Verified | VAJRA image lives here |
| TP-Link config ("mib0") | `0x3e0000–0x3f0000` | 64 KiB | Likely | Untouched until dumped; candidate for VAJRA settings (see below) |
| ART (Wi-Fi calibration) | `0x3f0000–0x400000` | 64 KiB | Verified | **Never write**, back up first |

Evidence:
- The stock U-Boot recovery command `erase 0x9f020000 +3c0000` defines the firmware region.
- The ath9k EEPROM pointer `0x1fff1000` sits inside ART.
- See [`PHASE1_FEASIBILITY.md`](PHASE1_FEASIBILITY.md) §5–6.

## VAJRA image inside the firmware region

```
0x000000  TP-Link v1 header (512 B, hw_id 0x07400006, salted MD5)
0x000200  Linux kernel, LZMA-compressed
ROOTFS_OFS (64 KiB aligned)  squashfs root filesystem
...       0xff padding up to 0x3c0000
```

- `packaging/vajra-fw` builds two image kinds from this layout:
  - the **flash image** (`vajra-fw build`): kernel + rootfs, `0xff`-padded to
    `0x3c0000` — what a flash write installs;
  - the **RAM-boot image** (`vajra-fw ramboot`): kernel only, file ends after
    the kernel — what the serial first boot loads into RAM
    ([`BOOT_PROCESS.md`](BOOT_PROCESS.md) §4).
  It refuses images that:
  - exceed `0x3c0000` bytes,
  - have a misaligned rootfs offset,
  - have an uncompressed kernel,
  - carry an LZMA stream without an uncompressed size (stock U-Boot cannot
    decompress those), or
  - contain a bootloader.
- `ROOTFS_OFS` is fixed per release once the kernel size is measured. Phase 4 measured it: the 6.12.119 console-first build is 1,375,984 bytes + the 512-byte header, 64 KiB-aligned to **ROOTFS_OFS = `0x160000`**, matching the device tree's fixed-partitions.

## Open decision
Where persistent VAJRA settings live. The options:
- **(a)** The 64 KiB TP-Link config block. It survives firmware upgrades and recovery, but reverting to stock firmware would find foreign data there (unknown effect).
- **(b)** A partition at the end of the firmware region. This shrinks the image budget and is erased by recovery.

To be decided in Phase 8 after the config block is dumped.

## Erase-block size
Likely 64 KiB, but unknown until the boot log shows the flash chip.
