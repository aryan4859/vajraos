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
| 2 | MIPS cross-compilation toolchain | **In progress:** builder, pinned sources and exit test written (`toolchain/`, `tests/toolchain/`); first full build pending |
| 3 | Minimal root filesystem | **In progress:** `vajra-init` (PID 1) written and tested on the host |
| 4 | Kernel build & device tree | Not started |
| 5 | First bootable image (RAM boot over serial first) | **In progress:** `vajra-fw` image builder/verifier written; it verifies TP-Link's genuine firmware |
| 6–7 | Ethernet / switch, Wi-Fi | Not started (needs kernel + hardware); `vajra-network` LAN/WAN logic host-tested |
| 8 | Network & firewall services | **In progress:** `vajra-firewall` ruleset generator done (host-tested) |
| 9 | Admin interface | Not started |
| 10 | Security features | **In progress:** DNS filtering, device visibility, MAC blocking done (host-tested) |
| 11 | Image validation & recovery documentation | Not started |

## Repository layout

```
VAJRA/
├── README.md
├── LICENSE                  (pending: license not yet chosen)
├── docs/                    ARCHITECTURE, HARDWARE, BOOT_PROCESS, FLASH_LAYOUT,
│                            SECURITY, DEVELOPMENT, PHASE1_FEASIBILITY (research record)
├── toolchain/               dev.Dockerfile (pinned Ubuntu 24.04); Phase 2: cross.Dockerfile,
│                            versions.sh (pinned sources), build.sh (resumable), run-cross.sh
├── kernel/config/, patches/ Phase 4
├── rootfs/                  init/ etc/ bin/ sbin/ lib/ usr/  (etc/vajra: default hostname, services)
├── modules/
│   ├── vajra-core/          vajra-init (PID 1) + vajra-config (config store), host-tested
│   ├── vajra-network/       LAN/WAN via rtnetlink, dnsmasq config, DHCP hook (host-tested)
│   ├── vajra-firewall/      ruleset generator, host-tested
│   ├── vajra-security/      DNS filtering, device list (host-tested)
│   └── vajra-control/       Phase 9
├── web/                     Phase 9
├── scripts/                 tplink-header.py (read-only header parser)
├── packaging/               vajra-fw: image builder/verifier (done)
├── tests/                   toolchain/, vajra-core/, packaging/
└── output/                  build outputs and downloads (git-ignored)
```

Empty directories hold a `.gitkeep` until their phase starts.

Several files are left over from early OpenWrt-based research and are not part of VAJRA: `upstream.lock`, `config/`, `build/`, `scripts/build-ib.sh`, `scripts/check-image.sh`, `docs/phase1-research.md`. They are kept for reference until a decision is made to remove them.

## Building and testing

Requirements: Docker. On Windows, use Git Bash or WSL2.

```sh
tests/run-all.sh                                    # every suite below
tests/toolchain/test-toolchain.sh                   # build the mips-linux-musl toolchain (first run ~1 h, resumable) and prove it under qemu-mips
tests/vajra-core/test-init.sh                       # build vajra-init against musl and run its PID 1 tests
tests/vajra-core/test-config.sh                     # vajra-config store and CLI
tests/vajra-firewall/test-firewall.sh               # ruleset, kernel acceptance, fail-closed cases
tests/vajra-network/test-network.sh                 # validation, dnsmasq config, netlink apply, DHCP hook
tests/vajra-security/test-security.sh               # DNS filter (live dnsmasq), device JSON
tests/packaging/test-fw.sh                          # build vajra-fw and test it against stock firmware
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

Not yet chosen. Until a `LICENSE` file is added, no license is granted.
