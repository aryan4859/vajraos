# VAJRA

**Secure the network. Control the flow.**

VAJRA is an independently developed embedded router firmware. It runs VAJRA's own init, network, firewall, security and control software on an upstream Linux kernel. It is **not** based on OpenWrt, LEDE, DD-WRT, Tomato, Gargoyle, Buildroot or any other firmware distribution.

> **Status: early development (pre-alpha).** Nothing here is ready to flash. No VAJRA image has been built or booted on hardware yet.

## Target hardware

| | |
|---|---|
| Device | TP-Link TL-WR740N v6 / v6.1 (hardware ID `0x07400006`) |
| SoC | Qualcomm Atheros QCA9533 (AP143 "Honey Bee" platform) |
| CPU | MIPS 24Kc, **big-endian**, MIPS32r2 |
| RAM / Flash | 32 MB / 4 MB SPI NOR (VAJRA image limit: 3840 KiB) |
| Wi-Fi | 2.4 GHz 802.11b/g/n, on-SoC (ath9k) |
| Bootloader | Stock TP-Link U-Boot 1.1.4. It is never modified. |

Full findings, with sources and confidence levels, are in [`docs/PHASE1_FEASIBILITY.md`](docs/PHASE1_FEASIBILITY.md).

## Architecture

```
                 VAJRA
       Independent Router Firmware
                       |
       +---------------+---------------+
       |               |               |
    VAJRA Core     VAJRA Network   VAJRA Security
    init, process  Ethernet, Wi-Fi firewall, DNS filtering,
    supervision,   DHCP, routing   device tracking,
    configuration                  access control
       |               |               |
       +---------------+---------------+
                       |
          Linux 6.12 LTS (mainline) + VAJRA device tree
                       |
              Qualcomm QCA9533 / TL-WR740N
```

Planned stack:
- Linux 6.12 LTS
- musl libc
- A cross-toolchain built by VAJRA's own scripts: binutils, GCC 14, musl
- VAJRA modules written in C

## Progress

| Phase | Area | State |
|---|---|---|
| 1 | Hardware research & feasibility | Done ([report](docs/PHASE1_FEASIBILITY.md)) |
| 2 | MIPS cross-compilation toolchain | **Done:** binutils 2.47 + GCC 14.4.0 + musl 1.2.6 + Linux 6.12.119 headers → `mips-linux-musl` (24Kc, soft-float, BE); static binary proven under `qemu-mips -cpu 24Kc`, vajra-init cross-builds ([tests/toolchain](tests/toolchain/test-toolchain.sh)) |
| 3 | Minimal root filesystem | **Done:** BusyBox 1.38.0 static (1.67 MB) + vajra-init as PID 1; squashfs 979 KB; boots to a shell under QEMU malta big-endian, 7/7 checks ([tests/kernel](tests/kernel/test-boot.sh)) |
| 4 | Kernel build & device tree | **Done:** mainline 6.12.119 + VAJRA QCA9533/WR740N device tree, console-first config; kernel.lzma 1.31 MB + 0.98 MB rootfs inside the 3.75 MB budget, ROOTFS_OFS measured at 0x160000 ([kernel/](kernel/README.md)) |
| 5 | First bootable image (RAM boot over serial first) | **In progress:** flash image + `vajra-ramboot.bin` (kernel-only TP-Link image for `bootm` from RAM) built; `vajra-fw verify` passes all checks incl. the stock-format LZMA size field; serial-boot runbook ready ([BOOT_PROCESS.md §4](docs/BOOT_PROCESS.md)); the boot itself needs hardware + approval |
| 6–7 | Ethernet / switch, Wi-Fi | Not started (needs kernel + hardware); `vajra-network` LAN/WAN logic host-tested |
| 8 | Network & firewall services | **In progress:** `vajra-firewall` ruleset generator done (host-tested) |
| 9 | Admin interface | Not started |
| 10 | Security features | **In progress:** DNS filtering, device visibility, MAC blocking done (host-tested) |
| 11 | Image validation & recovery documentation | **In progress:** recovery/backup procedures documented ([docs/RECOVERY.md](docs/RECOVERY.md)); rehearsal needs hardware + approval |

## Repository layout

```
VAJRA/
├── README.md
├── LICENSE                  MIT
├── docs/                    ARCHITECTURE, HARDWARE, BOOT_PROCESS, FLASH_LAYOUT,
│                            SECURITY, RECOVERY, DEVELOPMENT, PHASE1_FEASIBILITY (research record)
├── toolchain/               dev.Dockerfile (pinned Ubuntu 24.04); Phase 2: cross.Dockerfile,
│                            versions.sh (pinned sources), build.sh (resumable), run-cross.sh
├── kernel/config/, patches/ Phase 4
├── rootfs/                  etc/vajra/ (hostname, services, config, rc.boot/shutdown);
│                            build.sh stages BusyBox + vajra-init into the volume
├── modules/
│   ├── vajra-core/          vajra-init (PID 1) + vajra-config (config store), host-tested
│   ├── vajra-network/       LAN/WAN via rtnetlink, dnsmasq config, DHCP hook (host-tested)
│   ├── vajra-firewall/      ruleset generator, host-tested
│   ├── vajra-security/      DNS filtering, device list (host-tested)
│   └── vajra-control/       Phase 9
├── web/                     Phase 9
├── scripts/                 tplink-header.py (read-only header parser), fix-lzma-size.py
├── packaging/               vajra-fw: flash + RAM-boot image builder/verifier (done)
├── tests/                   toolchain/, kernel/, vajra-core/, vajra-network/, vajra-firewall/,
│                            vajra-security/, packaging/, scripts/
└── output/                  build outputs and downloads (git-ignored)
```

Empty directories hold a `.gitkeep` until their phase starts.

## Building and testing

Requirements: Docker. On Windows, use Git Bash or WSL2.

```sh
tests/run-all.sh                                    # every suite below
tests/toolchain/test-toolchain.sh                   # build the mips-linux-musl toolchain (first run ~1 h, resumable) and prove it under qemu-mips
tests/kernel/test-boot.sh                           # rootfs boots to a shell under QEMU malta, big-endian (first run builds a malta kernel)
tests/vajra-core/test-init.sh                       # build vajra-init against musl and run its PID 1 tests
tests/vajra-core/test-config.sh                     # vajra-config store and CLI
tests/vajra-firewall/test-firewall.sh               # ruleset, kernel acceptance, fail-closed cases
tests/vajra-network/test-network.sh                 # validation, dnsmasq config, netlink apply, DHCP hook
tests/vajra-security/test-security.sh               # DNS filter (live dnsmasq), device JSON
tests/packaging/test-fw.sh                          # build vajra-fw and test it against stock firmware
tests/scripts/test-tplink-header.sh                 # header parser against the genuine stock image (pinned download)
packaging/vajra-fw verify image.bin                 # check any image before it goes near a router

make -C modules/vajra-core CC=musl-gcc              # host build only
toolchain/run-cross.sh make -C modules/vajra-core CC=mips-linux-musl-gcc   # target build (Phase 2 toolchain, in Docker volume vajra-cross)
```

## Hardware safety rules

Firmware can permanently brick a router, so these rules are non-negotiable:

- Nothing is ever flashed automatically. Every hardware step needs explicit approval.
- Never write the U-Boot region (`0x000000–0x020000`, which also holds the MAC address).
- Never write the ART / Wi-Fi calibration region (`0x3f0000–0x400000`). Back it up first.
- VAJRA images must be ≤ `0x3c0000` bytes and carry hardware ID `0x07400006`. That way the stock TFTP recovery can always restore the router.
- A successful build does not mean the firmware boots. The first hardware test is a RAM-only boot over a 3.3 V serial console, with no flash write.
- Do not flash TP-Link "up_boot" stock images for recovery: they contain a bootloader.

## Security note

VAJRA targets a 2013-era 4 MB / 32 MB device. Its security features will be limited by that hardware, and they will be documented honestly as each phase lands.

## License

MIT — see [`LICENSE`](LICENSE).
