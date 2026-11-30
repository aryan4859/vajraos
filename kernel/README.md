# VAJRA kernel (Phase 4)

Linux 6.12 LTS, **unmodified mainline** sources (pinned with checksums in
[`toolchain/versions.sh`](../toolchain/versions.sh)), plus VAJRA's own device
tree. No firmware-distribution kernel tree, no OpenWrt patches.

```
kernel/
├── dts/qca9533.dtsi              SoC: QCA9533 "Honey Bee"/AP143, console-first
├── dts/qca9533_tl_wr740n_v6.dts  board: TL-WR740N v6 (LEDs, buttons, flash map)
├── config/vajra-wr740n-v6.config fragment, merged over arch/mips/configs/ath79_defconfig
├── config/vajra-initramfs.config overlay for the Phase 5 RAM-boot image
└── build.sh                      builds everything below (runs in the cross container)
```

## How it boots

The stock TP-Link U-Boot (1.1.4) is never modified and cannot pass a device
tree, so the DTB is **appended to the raw kernel** and the two are LZMA'd
together — the same flow U-Boot's TP-Link header support expects:

```
vmlinux --objcopy--> vmlinux.bin --cat dtb--> vmlinux-dtb.bin --xz lzma--> kernel.lzma --patch size--> kernel.lzma
```

`CONFIG_MIPS_RAW_APPENDED_DTB=y` makes the kernel look for the DTB right
after itself. Load address `0x80060000` is the mainline ath79 default
([`BOOT_PROCESS.md`](../docs/BOOT_PROCESS.md)); the entry point printed by
`build.sh` is what `vajra-fw build -E` / `vajra-fw ramboot -E` needs.

The final `--patch size` step is not cosmetic: stock U-Boot takes its LZMA
output bound from the stream header's uncompressed-size field, and `xz`
writes the unknown-size marker there instead (TP-Link's own image carries
the real size). `build.sh` patches the true size in and asserts it;
`vajra-fw` refuses kernels that still have the marker, and
[`scripts/fix-lzma-size.py`](../scripts/fix-lzma-size.py) does the same job
for existing artifacts.

## Console-first, by phase

| Feature | Status in this config | Phase that adds it |
|---|---|---|
| Serial console, earlycon | on | 4 |
| SPI NOR flash + fixed partitions | on | 4 |
| GPIO LEDs/buttons, watchdog | on | 4 |
| devtmpfs, tmpfs, squashfs | on | 4 |
| Ethernet (ag71xx) + S27 switch (ar8xxx) | **off** — neither driver is in mainline; they arrive as `kernel/patches/` + a config overlay | 6 |
| Wi-Fi (ath9k, mainline driver) | **off** — needs ART calibration path + size budget | 7 |
| USB, PCI, I2C | **off** — not on this board | — |

`kernel/patches/` is empty on purpose: today nothing needs patching — the
device tree is copied in by `build.sh` (idempotent), not patched in.

## Build

```sh
toolchain/run-cross.sh bash /src/kernel/build.sh                # flash kernel (kernel.lzma)
toolchain/run-cross.sh bash /src/rootfs/build.sh                # rootfs staging (see rootfs/)
toolchain/run-cross.sh bash /src/kernel/build.sh ROOTFS_DIR=/x/kernel/rootfs   # + initramfs (RAM-boot image)
```

First build also validates the exit criterion: `kernel.lzma` must leave room
for the rootfs inside the `0x3c0000` firmware region
([`FLASH_LAYOUT.md`](../docs/FLASH_LAYOUT.md)). `build.sh` prints the measured
sizes and the kernel entry point, and fails if the budget is exceeded.
