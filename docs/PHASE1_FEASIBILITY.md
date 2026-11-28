# VAJRA — Phase 1: Hardware Research & Feasibility (Independent Firmware)

*Secure the network. Control the flow.*

Date: 2026-11-28 · Target: TP-Link TL-WR740N v6.1 · Scope: research only. No router access, no flashing.
This report supersedes the earlier OpenWrt-based research notes (`docs/phase1-research.md`, removed from the tree in November 2026; this report is the record).

**Classification:**
- **VERIFIED**: confirmed from source code or a binary I inspected in this session.
- **LIKELY**: strong indirect evidence.
- **UNKNOWN**: needs the physical unit or more evidence.
- **UNSUPPORTED**: does not exist upstream.

**Evidence sources used:**
- **[ML]** Mainline Linux, `torvalds/linux` master (fetched 2026-11-28). Tags such as `v6.12` are named explicitly where used.
- **[STOCK]** TP-Link official firmware `TL-WR740N_V6_180328.zip` from `static.tp-link.com`. The image is `wr740nv6_wr741ndv6_en_3_16_9_up_boot(180328).bin`, sha256 `a712460ea6109d96c1ebfcae600c659e33283460409496e458ab7277920a0fdb`. It contains an embedded **U-Boot 1.1.4 (Mar 28 2018)**, which I decompressed and analysed statically (`scripts/tplink-header.py` parses the header).
- **[REF]** Third-party GPL hardware descriptions. These are used only as a register/GPIO cross-check, never as code or as a foundation: `ar71xx/mach-tl-wr841n-v9.c`, `tplinkpart.c`, `mktplinkfw.c`, and `ath79/dts/qca953x.dtsi` from the OpenWrt tree.

---

## 1. TL-WR740N v6.1 hardware report

| Item | Finding | Class | Evidence |
|---|---|---|---|
| Board platform | QCA **AP143** reference design, "Honey Bee" (QCA953x) | VERIFIED | [STOCK] U-Boot strings `ap143-2.0 - Honey Bee 1./2.`, prompt `ap143-2.0>` |
| Hardware ID | `0x07400006`, hw_rev `1` | VERIFIED | [STOCK] header at 0x0 and at the inner header 0x20200 |
| Shared firmware | The same stock image is used for **WR740N v6 and WR741ND v6** | VERIFIED | [STOCK] file name `wr740nv6_wr741ndv6_en_...` |
| "v6.1" vs "v6" | TP-Link publishes only "V6" firmware, and there is no separate v6.1 ID in firmware or bootloader. v6.1 is most likely a PCB/BOM minor revision under the same HWID. | LIKELY | Download page lists only V6. Must be confirmed from the label and the boot log. |
| Exact SoC revision | Mainline knows both `REV_ID_MAJOR_QCA9533` and `..._QCA9533_V2`; U-Boot has "Honey Bee 1." and "2." strings. Which revision is on v6.1 is not known. | UNKNOWN | [ML] `arch/mips/ath79/early_printk.c`. Read `REV_ID` from the boot log. |
| CPU | MIPS 24Kc, MIPS32r2 | VERIFIED | [REF] `qca953x.dtsi` `mips,mips24Kc`; [ML] ATH79 `select SYS_HAS_CPU_MIPS32_R2` |
| CPU clock 560 MHz | From the brief; computed at runtime from PLL registers | UNKNOWN | [ML] `arch/mips/ath79/clock.c` `qca953x_clocks_init` |
| **Endianness** | **Big-endian.** The brief's "little-endian" is incorrect for this SoC. | VERIFIED | [ML] `arch/mips/Kconfig` ATH79 selects only `SYS_SUPPORTS_BIG_ENDIAN`; [STOCK] header fields are big-endian; reference build used `mips_24kc` (not `mipsel`) |
| RAM size | 32 MB per the brief. U-Boot detects it at runtime and passes `mem=%luM`. | LIKELY | [STOCK] `memsize`, `mem=%luM`. Confirm from the boot log. |
| RAM / flash chip models | Not determinable without the board | UNKNOWN | U-Boot prints `Flash Manuf Id`/`DeviceId` at boot |
| Ethernet | One GMAC to the built-in **Atheros S27** switch (4 LAN); WAN on PHY4 via GMAC0 (MII) | VERIFIED | [STOCK] `ATHRS27: resetting s27`, `Honey Bee ----> MAC 1 S27 PHY`; [REF] `qca953x.dtsi` `builtin-switch`, `qca,ar8229`; `mach-tl-wr841n-v9.c` `tl_ap143_setup()` |
| Wi-Fi | On-SoC 2.4 GHz 802.11n WMAC at `0x18100000` (ath9k family) | VERIFIED | [REF] `qca953x.dtsi` `qca,qca9530-wmac`; [ML] `ath9k/ahb.c` `qca,qca9530-wifi` |
| UART | 16550-compatible at `0x18020000` → Linux `ttyS0`; U-Boot 115200 baud | VERIFIED | [ML] `early_printk.c` routes QCA9533 to `prom_putchar_ar71xx`; [REF] `ns16550a@18020000`; [STOCK] `baudrate=115200`, `console=ttyS0,115200` |
| UART header pinout on PCB | Not documented in any source I could read | UNKNOWN | Needs a board photo or continuity check |
| MAC address | Flash offset `0x1fc00` (in the U-Boot block). LAN = base, WAN = base+1, WLAN = base | VERIFIED | [REF] `tl_ap143_setup()`; [STOCK] `Fetching MAC Address from 0x%p` |
| LEDs (GPIO, active-low) | system 1, wan-orange 2, qss 3, wan-green 4, lan4 11, wlan 13, lan3 14, lan2 15, lan1 16 | VERIFIED (v6) / LIKELY (v6.1) | [REF] `mach-tl-wr841n-v9.c:76-84` |
| Buttons | reset GPIO 12, wifi GPIO 17 (active-low) | VERIFIED (v6) / LIKELY (v6.1) | [REF] `mach-tl-wr841n-v9.c:86-87` |

## 2. QCA9533 architecture

Memory map, from KSEG1 uncached addresses:

| Block | Physical | Class | Source |
|---|---|---|---|
| DRAM | 0x00000000 (KSEG0 0x80000000) | VERIFIED | MIPS32 standard; U-Boot loads at 0x80xxxxxx |
| DDR controller | 0x18000000 | VERIFIED (ref) | [REF] dtsi |
| UART | 0x18020000 | VERIFIED (ref) | [REF] dtsi; [ML] early_printk |
| GPIO / pinmux | 0x18040000 / 0x1804002c | VERIFIED (ref) | [REF] dtsi |
| PLL | 0x18050000 | VERIFIED | [ML] `clock.c` `qca,qca9530-pll` |
| Watchdog / reset / misc-intc | 0x18060008 / 0x1806001c | VERIFIED (ref) | [REF] dtsi |
| GMAC config (switch/PHY4 mux) | 0x18070000 | VERIFIED (ref) | [REF] dtsi `qca,ar9330-gmac` |
| WMAC | 0x18100000 | VERIFIED (ref) | [REF] dtsi |
| Ethernet MAC (GMAC0/1) | 0x19000000 / 0x1a000000 | VERIFIED (ref) | [REF] dtsi |
| SPI controller + memory-mapped NOR | 0x1f000000 (flash at KSEG1 0x9f000000) | VERIFIED | [STOCK] `bootcmd=bootm 0x9f020000`; [REF] dtsi |
| ART calibration (memory-mapped) | 0x1fff1000 | VERIFIED | [REF] `tl_ap143_setup()` `ee = KSEG1ADDR(0x1fff1000)` |

## 3. Mainline Linux hardware support

Kernel choice: **Linux 6.12 LTS** (projected EOL Dec 2028 per kernel.org [VERIFIED]). 6.6 LTS (EOL Dec 2027) is a fallback if 6.12 is too large.

| Function | Mainline driver / compatible | Class |
|---|---|---|
| SoC detection, IRQ, timers | `arch/mips/ath79` (knows QCA9533 and QCA9533_V2) | VERIFIED |
| Clocks | `clock.c` `qca,qca9530-pll` | VERIFIED |
| Early console | `early_printk.c` (QCA9533 → 16550 path) | VERIFIED |
| Serial | `8250` with `ns16550a` | LIKELY (generic driver; QCA9533 node not in mainline) |
| Ethernet MAC | `drivers/net/ethernet/atheros/ag71xx.c` `qca,qca9530-eth` (GMII allowed on mac_idx 1) | VERIFIED |
| Wi-Fi | `ath9k/ahb.c` `qca,qca9530-wifi`; calibration via **nvmem cell "calibration"** (`ath9k/init.c:569-577`) | VERIFIED |
| GPIO | `gpio-ath79.c` declares `qca,ar7100-gpio`, `qca,ar9340-gpio`; the QCA953x block is ar9340-style per [REF] | LIKELY |
| SPI NOR | `spi-ath79.c` `qca,ar7100-spi` + `spi-nor` | LIKELY |
| Reset controller | `reset-ath79.c` `qca,ar7100-reset` | LIKELY |
| **SoC `.dtsi` for QCA953x** | Mainline `arch/mips/boot/dts/qca/` has only ar9132/ar9331 boards | **UNSUPPORTED** → VAJRA writes `qca9533.dtsi` + `tl-wr740n-v6.dts` |
| **Built-in S27 switch (`ar8229`)** | Mainline DSA `ar9331.c` binds only `qca,ar9331-switch` | **UNSUPPORTED / UNKNOWN**. Highest technical risk (see §9) |
| **GMAC PHY4/switch mux (0x18070000)** | No `qca,ar9330-gmac` binding in mainline | **UNSUPPORTED** → small VAJRA kernel patch or early setup |
| TP-Link header MTD parser | Not in mainline | UNSUPPORTED. Not needed: use DT `fixed-partitions` |

## 4. Wireless driver availability

- **Kernel:** `ath9k` + `mac80211` + `cfg80211` are mainline and support the QCA953x WMAC [VERIFIED].
- **Calibration:** ath9k reads the `calibration` nvmem cell. VAJRA's DTS defines a read-only nvmem cell in the ART partition at offset 0x1000 (memory-mapped 0x1fff1000) [VERIFIED offset; nvmem cell layout to be confirmed by dump in Phase 7].
- **Userspace:** `hostapd` (BSD licence) for AP/WPA2, `iw` for configuration, `libnl` (LGPL) as the netlink library. These are individual upstream projects, allowed by the brief [LIKELY fit; sizes measured in Phase 7].
- **Regulatory:** `wireless-regdb` (or the built-in regdb) is required for legal channel and power settings [LIKELY].
- **Firmware blobs:** none. ath9k needs no loadable firmware [VERIFIED by driver design].

## 5. Bootloader & image format (from TP-Link's own U-Boot)

| Finding | Class |
|---|---|
| U-Boot 1.1.4 (Mar 28 2018), QCA SDK-based | VERIFIED (for the bootloader shipped in the 180328 image) |
| Whether *your* unit's installed U-Boot is this build | UNKNOWN. Read the boot banner over serial. |
| `bootcmd=bootm 0x9f020000`: boots the TP-Link-header firmware at flash 0x20000 | VERIFIED |
| `bootdelay=1`; autoboot stop string **`tpl`**; prompt `ap143-2.0>` | VERIFIED (`bootstopkey`, `Autobooting in %d seconds`, `tpl`) |
| Commands available: `tftpboot`, `bootm`, `md`, `cp`, `erase`, `progmac` | VERIFIED |
| **TFTP firmware recovery:** router `192.168.0.86`, server `192.168.0.66`, file **`wr740nv6_tp_recovery.bin`**, loaded to `0x80800000`, product-ID check, then `erase 0x9f020000 +3c0000; cp.b 0x80800000 0x9f020000 3c0000` (or from `0x80820200` for "up_boot" images) | VERIFIED (strings adjacent in the binary; filename concatenation `wr740nv6` + `_tp_recovery.bin` is LIKELY) |
| Recovery trigger (which button, held when) | UNKNOWN. The code path (`is_auto_upload_firmware`) exists, but the trigger is not visible in strings. **Not to be assumed.** |
| Recovery never writes U-Boot (0x0–0x20000) or ART (0x3f0000+) | VERIFIED (erase range 0x020000–0x3e0000) |
| Image header: TP-Link v1, 512 bytes, big-endian; fields per `mktplinkfw.c struct fw_header` (vendor, fw_version, hw_id, hw_rev, two MD5s, kernel_la/ep, fw_length, kernel/rootfs offsets and lengths) | VERIFIED (parsed stock image with this layout) |
| Stock: `kernel_la=0x80002000`, `kernel_ep=0x801cd790`, kernel at +0x200 (LZMA, `5d 00 00 00 02`), squashfs at +0x100000 | VERIFIED |
| U-Boot takes the load/entry address from the header (the stock kernel uses 0x80002000; third-party images used 0x80060000; both boot) | LIKELY |
| U-Boot verifies the header MD5 before booting | UNKNOWN. Static analysis of the code (not just strings) is needed. Phase 4. |
| **Stock "up_boot" images embed a bootloader.** Flashing stock firmware via the web UI can rewrite U-Boot. | VERIFIED (outer header `boot_len=0xc445`, U-Boot at +0x200). This is a hazard for recovery docs. |
| Safe first-boot path: stop autoboot (`tpl`), `tftpboot` a VAJRA kernel+initramfs into RAM, then `bootm`. **No flash write.** | LIKELY. Needs a serial adapter and your approval. |

## 6. Flash layout & memory constraints

| Region | Range | Size | Class | Rule |
|---|---|---|---|---|
| U-Boot (incl. MAC @0x1fc00) | 0x000000–0x020000 | 128 KiB | VERIFIED | **Never write** |
| Firmware (header + kernel + rootfs) | 0x020000–0x3e0000 | **3840 KiB (0x3c0000)** | VERIFIED (recovery erase range; `mktplinkfw` `fw_max_len 0x3c0000`) | VAJRA image ≤ 0x3c0000 so TFTP recovery can always restore it |
| TP-Link config ("mib0" in SDK naming) | 0x3e0000–0x3f0000 | 64 KiB | LIKELY | Leave untouched until dumped |
| ART (Wi-Fi calibration) | 0x3f0000–0x400000 | 64 KiB | VERIFIED | **Never write**; back up first |

Notes:
- Flash erase-block size is UNKNOWN (U-Boot prints it at boot). 64 KiB is LIKELY.
- The stale SDK `mtdparts=` string in U-Boot's default `bootargs` (`32k(u-boot1),32k(u-boot2),3008k(rootfs),...`) does **not** match the TP-Link layout, which is defined by the header and the recovery code. VAJRA must set its own partitions in DT.

Budget (LIKELY, to be measured):

| Part | Estimate | Basis |
|---|---|---|
| Header | 0.5 KiB | VERIFIED |
| Kernel (LZMA) | ~1.5–2.2 MB | Reference: a 4.14 kernel with ath9k measured **1,441,792 B LZMA** in this session; 6.12 will be larger by an unmeasured amount |
| Rootfs (squashfs-xz) | ~1.3–2.0 MB | Reference: a minimal router userspace measured **1.65 MB** |
| Writable config | ≥ 64 KiB | VAJRA's own config partition inside the firmware region |

- RAM 32 MB: kernel + mac80211 + conntrack + hostapd + dnsmasq-class services must fit. With no swap, the rootfs runs from squashfs (XIP is not possible) and `/tmp` in RAM. Target: ≥ 8 MB free after boot (VAJRA design goal).

## 7. Cross-compilation toolchain recommendation

Built by VAJRA's own scripts: binutils → GCC stage 1 → Linux UAPI headers → libc → GCC final. No third-party toolchain builder or distribution SDK.

| Component | Version | Notes | Class |
|---|---|---|---|
| Target triple | `mips-linux-musl` (big-endian), `-march=24kc -msoft-float` (24Kc has no FPU) | | VERIFIED (BE); LIKELY (no FPU, standard for 24Kc) |
| binutils | 2.45.x (latest is 2.47) | 6.12 needs ≥ 2.25 | VERIFIED minimum (`Documentation/process/changes.rst` @v6.12) |
| GCC | 14.x | 6.12 needs ≥ 5.1. Kernel master now needs ≥ 8.1 / binutils ≥ 2.30, which matters for later upgrades. GCC 15/16 with 6.12 may need backported fixes. | VERIFIED minimums; LIKELY that 14.x builds 6.12 cleanly (proven in Phase 2/4) |
| libc | musl 1.2.6 | see §8 | VERIFIED latest release |
| Kernel headers | from Linux 6.12.y | | — |
| Host | Ubuntu 24.04 in WSL2, sources on ext4 (not `/mnt/d`) | Ubuntu 24.04 is not yet installed on this PC; Docker Desktop is available | VERIFIED host state |

Every patch needed for toolchain or kernel builds will be recorded in `kernel/patches/` and `toolchain/patches/` with its reason.

## 8. musl vs uClibc-ng

| Criterion | musl 1.2.6 | uClibc-ng 1.0.60 |
|---|---|---|
| Licence | MIT (no relinking obligation) | LGPL-2.1 |
| MIPS32 big-endian | Yes | Yes |
| Size | Small. Static-link friendly; dynamic `libc.so` is ~600–700 KB on MIPS [LIKELY] | Configurable (features can be compiled out), can be smaller |
| Correctness / security | Clean modern code base, strict POSIX, time64 by default (Y2038-safe on 32-bit) | Older code lineage; glibc-compat oriented |
| Maintenance | Active, single coherent upstream | Active, smaller team |
| Third-party compat (hostapd, dropbear, BusyBox, nftables, dnsmasq) | All build on musl [LIKELY, widely used] | All build |
| Threading / DNS | Full; TCP DNS fallback since 1.2.4 [LIKELY] | Full |

**Recommendation: musl.** Time64 and the MIT licence are decisive for a product. uClibc-ng's size advantage matters only if Phase 3 measurements show musl doesn't fit, which is UNKNOWN but unlikely.

## 9. Feasibility assessment

**Verdict: FEASIBLE, with one major technical risk and one hard prerequisite.**

What works in VAJRA's favour:
- The SoC core, Ethernet MAC, Wi-Fi, clocks and UART are already in mainline.
- The image format and recovery behaviour are now known from TP-Link's own bootloader.
- Recovery cannot overwrite U-Boot or ART.

| Risk | Impact | Class | Plan |
|---|---|---|---|
| Built-in S27/AR8229 switch has no mainline driver | LAN ports may not work, or work only as an unmanaged switch | UNKNOWN | Phase 6: test the default switch state; if needed, write a minimal VAJRA switch driver or extend the mainline `ar9331` DSA driver (register map is close; cross-check against [REF] GPL descriptions) |
| GMAC PHY4 mux not in mainline | WAN port dead | UNSUPPORTED | Small kernel patch, documented |
| 6.12 kernel + rootfs exceed 0x3c0000 | No room for features | LIKELY tight | Measure early (Phase 4). Aggressive kernel config, xz squashfs, 6.6 as fallback |
| 32 MB RAM with 6.12 + mac80211 | Instability or OOM | LIKELY tight | Measure the memory footprint in emulation, then on the device |
| **No serial console** | Cannot debug boot; recovery depends on an unknown button trigger | **Prerequisite** | A 3.3 V USB-UART adapter is required before any hardware test |
| Different U-Boot on the unit | Different recovery behaviour | UNKNOWN | Read the boot banner first, then re-validate §5 |
| Stock "up_boot" images rewrite U-Boot | Bricking risk when returning to stock | VERIFIED | Recovery docs must use stripped (no-boot) stock images only |

Emulation: QEMU has no QCA9533 machine [LIKELY]. Use `qemu-system-mips -M malta -cpu 24Kc` (big-endian) for the kernel-agnostic userspace, init and service tests, and `qemu-mips` user mode for binaries. Board-specific code can only be proven on hardware.

## 10. Implementation roadmap

Each phase ends with verifiable exit criteria. Hardware steps need your explicit approval.

| Phase | Deliverable | Exit criteria |
|---|---|---|
| 2 Toolchain | `toolchain/build.sh`: binutils 2.45 / GCC 14 / musl 1.2.6 / 6.12 headers, pinned by sha256, run in a container | Hello-world static binary runs under `qemu-mips -cpu 24Kc`; versions and logs recorded |
| 3 Rootfs | BusyBox + VAJRA PID 1 (`modules/vajra-core`), squashfs-xz builder | Boots to a shell under QEMU malta; size report |
| 4 Kernel | 6.12 config (`kernel/config/`), `qca9533.dtsi` + `tl-wr740n-v6.dts`, LZMA image; malta build for emulation | Builds; size of board kernel ≤ budget; DT validated with `dtc`/`dt-schema` |
| 5 First image | `packaging/`: VAJRA TP-Link v1 header writer (own code from the documented format) + validator | Header round-trips through the parser; size ≤ 0x3c0000; hw_id 0x07400006. **First hardware test is a RAM-only `tftpboot` over serial, with approval.** |
| 6 Ethernet | ag71xx + switch + PHY4 mux | LAN and WAN link and traffic on the device |
| 7 Wi-Fi | ath9k + nvmem calibration + hostapd | AP up with WPA2, calibration read from ART read-only |
| 8 Net/firewall | `vajra-network`, `vajra-firewall` (nftables or iptables-legacy, decided by size measurement) | NAT/DHCP/DNS working; firewall rules tested in QEMU, then on the device |
| 9 Control | `vajra-control` API + `web/` UI (static assets, minimal HTTP server) | Size and RAM within budget; auth required; LAN-only |
| 10 Security | DNS filtering, device visibility, access policies | Functional tests and memory caps |
| 11 Validation & recovery | Recovery docs (serial, TFTP once the trigger is verified, SPI programmer), full flash backup procedure | Recovery rehearsed with approval |

## Open items needing you
1. Router label photo showing "Ver: 6.x".
2. A **3.3 V USB-UART adapter** is required before Phase 5. A CH341A + SOIC-8 clip is strongly recommended for a full flash backup and as a last-resort recovery.
3. Approval to install Ubuntu 24.04 in WSL2 on drive D: (C: has only about 10 GB free).
4. What to do with the earlier OpenWrt research artefacts: `upstream.lock`, `config/variants.txt`, `scripts/build-ib.sh`, `scripts/check-image.sh`, `build/Dockerfile`, `out/`, `docs/phase1-research.md` — **decided 2026-11-28: removed.**
