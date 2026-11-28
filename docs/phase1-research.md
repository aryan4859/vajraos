> **SUPERSEDED** by `docs/PHASE1_FEASIBILITY.md`. VAJRA is independent firmware, not OpenWrt-based. Corrections: the console is `ttyS0` (16550), not `ttyATH0`; the recoverable firmware region is 0x3c0000 (not 3968 KiB).

# VAJRA — Phase 1: Hardware & Upstream Compatibility Research

*Secure the network. Control the flow.*

Date: 2026-11-28 · Target: TP-Link TL-WR740N v6.1 · Status: research only. No hardware has been touched.

Every claim below is tagged:
- **[V]** Verified from upstream source or official download servers (citation given).
- **[K]** From prior knowledge. Not re-fetched in this session, so treat it as likely but unconfirmed.
- **[A]** Assumption that needs confirming on the physical unit or in stock firmware.

All source citations are pinned to tag `v19.07.10` (commit `d03dc49943db1d02ff89e056a18eefe5e2d51dec`; GitHub and git.openwrt.org agree) unless noted.

---

## 1. Hardware compatibility report

| Item | Value | Tag | Source |
|---|---|---|---|
| SoC | QCA9533 (AP143 reference design) | V | `target/linux/ar71xx/files/arch/mips/ath79/mach-tl-wr841n-v9.c` (`tl_ap143_setup()`); tiny kernel config enables `CONFIG_SOC_QCA953X=y` (`target/linux/ar71xx/tiny/config-default`) |
| Closest sibling | "very similar to the TL-WR841N v10" | V | Commit `840bfa8549e6` "ar71xx: Add TP-Link TL-WR740N v6 support to trunk" (SVN r49245) |
| Kernel machine | `ATH79_MACH_TL_WR740N_V6`, name `"TL-WR740N-v6"`, title `"TP-LINK TL-WR740N/ND v6"` | V | `mach-tl-wr841n-v9.c:456`, `machtypes.h:296` |
| Board detection | Machine string `*"TL-WR740N/ND v6"` maps to board `tl-wr740n-v6` | V | `target/linux/ar71xx/base-files/lib/ar71xx.sh:1353` |
| Ethernet | Built-in AR933x-style switch. eth1 = LAN (GMII to switch), eth0 = WAN (PHY4, MII, 100 Mbit/s) | V | `tl_ap143_setup()` |
| Wi-Fi | On-SoC WMAC (ath9k), calibration data read from flash 0x1fff1000 (in ART) | V | `tl_ap143_setup()` (`ee = KSEG1ADDR(0x1fff1000)`) |
| MAC address | Flash offset 0x1fc00 (inside the u-boot partition). LAN = base, WAN = base+1, WLAN = base | V | `tl_ap143_setup()` (`mac = KSEG1ADDR(0x1f01fc00)`) |
| LEDs (GPIO, active low) | system 1, wan-orange 2, qss 3, wan-green 4, lan4 11, wlan 13, lan3 14, lan2 15, lan1 16 | V | `mach-tl-wr841n-v9.c:76-84` |
| Buttons | reset GPIO 12 (`KEY_RESTART`), wifi GPIO 17 (`KEY_RFKILL`) | V | `mach-tl-wr841n-v9.c:86-87, 328-343` |
| Serial | AR933x UART driver, so the console is `ttyATH0`. The v6 image definition sets no `CONSOLE`, and the baud rate is unconfirmed (115200 is typical on siblings) | V / A | `tiny/config-default` (`CONFIG_SERIAL_AR933X_CONSOLE=y`); `image/generic.mk` siblings |
| CPU / RAM / flash | MIPS 24Kc 560 MHz / 32 MB / 4 MB SPI NOR | A | Matches the user brief. Upstream code confirms 4 MB through the layout below; RAM is not visible in the source |
| **"v6.1" revision** | Upstream knows only "v6" (HWID `0x07400006`, HWREV `0x1`). Nothing in OpenWrt mentions v6.1. | **A — must verify** | Check the label and the stock firmware header (see §6) |

**Compatibility verdict:** OpenWrt supports TL-WR740N v6 **only in the legacy `ar71xx` target**. The profile was never ported to `ath79`: it is absent from `ath79/image/tiny-tp-link.mk` and `ath79/dts/` in openwrt-19.07, 21.02, 22.03, 23.05, 24.10 and main, all of which were checked. `ar71xx` was removed after the 19.07 branch.

## 2. OpenWrt source version recommendation

**Recommendation: OpenWrt `v19.07.10`, target `ar71xx`, subtarget `tiny`, profile `tl-wr740n-v6`.**

| Option | Verdict | Reason |
|---|---|---|
| **19.07.10 ar71xx/tiny** | **Recommended** | Last release that has the v6 profile [V]. Kernel 4.14.275 [V: `include/kernel-version.mk`]. Its official build enabled the profile (`CONFIG_TARGET_DEVICE_ar71xx_tiny_DEVICE_tl-wr740n-v6=y` in `config.buildinfo`) **but published no image** [V], because the default set (LuCI included) overflows 4 MB. A trimmed custom build is required. |
| 18.06.9 ar71xx/tiny | Fallback only | Last release that **published** official v6 images [V]: `openwrt-18.06.9-ar71xx-tiny-tl-wr740n-v6-squashfs-{factory,sysupgrade}.bin`, sysupgrade size 3,670,020 B. Older kernel (4.9) and older userspace. Useful as a known-good reference image. |
| 21.02 to 24.10 / main ath79 | Not supported | No v6 DTS or profile [V]. Even the QCA9533 sibling `tplink_tl-wr841-v9` inherits `DEFAULT := n` from `Device/tplink-4mlzma` (24.10 `common-tp-link.mk:45-50`) and has no published image in 21.02.7, 23.05.5 or 24.10.0 [V]. Porting v6 to ath79 would mean writing a new DTS. Under the "never invent a profile" rule, that needs hardware verification (serial log, GPIO confirmation) first. It is a possible later track, not Phase 3. |

Image Builder and SDK for 19.07.10 ar71xx/tiny are published with sha256 [V, `sha256sums`]:
- `openwrt-imagebuilder-19.07.10-ar71xx-tiny.Linux-x86_64.tar.xz` `875ac28700b4b7c7f9c700268794bcc1e00f3937823088d4274fe09925b10045`
- `openwrt-sdk-19.07.10-ar71xx-tiny_gcc-7.5.0_musl.Linux-x86_64.tar.xz` `e0c6c01f96804a0bd4b6311e2b4e3abc7749d828ecb1b96e799fc6898008c1a0`

### Security limitations of 19.07.10 (must be shown to every user of VAJRA)
- The 19.07 series is end-of-life; 19.07.10 was its final release [K]. It has had no upstream security fixes since then.
- Linux 4.14 is upstream EOL (around January 2024) [K]. Kernel CVEs found after that are unpatched.
- Userspace (dnsmasq, dropbear, hostapd/wpad, busybox, TLS libraries) is frozen at 2022 versions [V for the version freeze; specific CVEs not enumerated here].
- `wpad-mini` is the default [V: `ar71xx/tiny/target.mk`]. Assume WPA2-PSK only (no WPA3/SAE) unless a larger wpad is proven to fit [A].
- Hardware: only 32 MB RAM and no free flash, so mitigations that need space (full IPv6 firewall plus big blocklists, HTTPS admin with large certs) compete for space.
- **Position for VAJRA:** a hardened legacy/LAN appliance. Do not market it as "secure". Disable WAN-side admin entirely. Document it as unsuitable for internet-facing high-risk use.

## 3. Device profile and image format

| Field | Value | Source |
|---|---|---|
| Profile | `tl-wr740n-v6` | `ar71xx/image/tiny-tp-link.mk:419-426` |
| Inherits | `Device/tplink-4mlzma` → `Device/tplink-lzma` → `Device/tplink` | `ar71xx/image/common-tp-link.mk:44-96` |
| BOARDNAME | `TL-WR740N-v6` | tiny-tp-link.mk |
| DEVICE_PROFILE | `TLWR740` | tiny-tp-link.mk |
| TPLINK_HWID / HWREV / header | `0x07400006` / `0x1` / v1 | tiny-tp-link.mk, common-tp-link.mk |
| Flash layout ID | `4Mlzma`: kernel load/entry `0x80060000`, `fw_max_len 0x3c0000`, `rootfs_ofs 0x100000` | `tools/firmware-utils/src/mktplinkfw.c:130-134` |
| IMAGE_SIZE limit | `3904k` | common-tp-link.mk:95 |
| Kernel | `kernel-bin | patch-cmdline | lzma` | common-tp-link.mk:52 |
| Images | `factory.bin` (`append-rootfs | mktplinkfw factory`), `sysupgrade.bin` (`... mktplinkfw sysupgrade`) | common-tp-link.mk:54-55 |
| Expected filenames | `openwrt-19.07.10-ar71xx-tiny-tl-wr740n-v6-squashfs-factory.bin`, `...-squashfs-sysupgrade.bin` | Pattern verified against the published 18.06.9 names. **No 19.07.10 file exists upstream**, so ours will be locally built and unofficial. |
| sysupgrade support | `tl-wr740n-v6` is in the TP-Link header check list | `ar71xx/base-files/lib/upgrade/platform.sh:475` |

**Silent-failure trap [V]:** `Build/mktplinkfw` is prefixed with `-` and ends in `|| rm -f $@` (common-tp-link.mk:22-32). An oversized image is **deleted without failing the build**. VAJRA's build script must assert that both `.bin` files exist and are ≤ 3904 KiB.

## 4. Flash and RAM limitations

Flash map, from the `tp-link` MTD parser (`ar71xx/files/drivers/mtd/tplinkpart.c`; probe list `"tp-link"` in `mach-tl-wr841n-v9.c:91`) [V]:

| Partition | Offset | Size | Notes |
|---|---|---|---|
| u-boot | 0x000000 | 128 KiB | Holds the MAC at 0x1fc00. **Never write.** |
| firmware | 0x020000 | 3968 KiB | kernel + squashfs rootfs + jffs2 overlay (split by the parser from the TP-Link header) |
| art | 0x3F0000 | 64 KiB | Wi-Fi calibration. **Never write.** Back it up before any flash. |

Budget:
- Image must be ≤ 3904 KiB (3,997,696 B) [V]. Free overlay ≈ 3968 KiB − image size, rounded to 64 KiB erase blocks [A on block size].
- Reference: the 18.06.9 v6 image (no LuCI) is 3,670,020 B, leaving about 380 KiB of overlay [V for size, derived for overlay].
- The 19.07.10 default tiny manifest (104 packages, including the whole `luci-*` stack, `ppp`, `odhcpd-ipv6only`, `opkg`) does **not fit** [V by absence of images].
- Consequences for VAJRA: **no LuCI**, no opkg installs at runtime (packages are baked in), and the UI must be static files plus `uhttpd`/`rpcd`/`ubus`, which are already in the base set. DNS filtering means dnsmasq `address=/domain/` rules with small curated lists in RAM, not adblock feeds of 100k+ entries.
- RAM 32 MB: no swap, and tmpfs shares RAM. Keep blocklists to roughly the low tens of thousands of entries, and keep conntrack/stats in RAM with bounded size [A; measure in Phase 6].

## 5. Build dependency verification (host)

Inspected on this machine:

| Check | Result |
|---|---|
| OS | Windows 10 Home 19045 |
| WSL | Version 2 available. **Only `docker-desktop` distro installed; Ubuntu 24.04 is NOT installed.** |
| Docker Desktop | Installed (WSL2 backend, currently stopped) |
| Git (Windows) | 2.56.0 |
| `gh` | 2.106.0, **not authenticated** (not required) |
| CPU / RAM | 8 logical cores / 15.8 GB |
| Disk | **C: 10.6 GB free** (too little; WSL VHDs default to C:) · D: 283.6 GB free |
| Repo `D:\vajraos` | Empty git repo (`master`, no commits) |

19.07.10 host requirements (`include/prereq-build.mk`) [V]:
- **Requires Python 2.7** (`SetupHostCommand,python,Please install Python 2.x`, line 149). **Ubuntu 24.04 does not package Python 2** [K].
- GCC/g++, GNU tar/find/bash/patch/diff/awk/grep/getopt/stat, unzip, bzip2, wget, perl 5, git ≥ 1.7.12.2, file.
- 19.07-era host tools are also known to break with GCC 11+ / glibc 2.34+ [K].

**Conclusion:** Ubuntu 24.04 should be the WSL2 host, but the build root should be a **pinned container from 19.07's era** (Ubuntu 18.04: GCC 7.5, matching the SDK's `gcc-7.5.0`, plus Python 2.7). The source tree must live on the Linux ext4 filesystem, **not** on `/mnt/d` (NTFS is case-insensitive and slow) [K]. Move the WSL distro VHD to D:.

## 6. Risks and recovery requirements

| Risk | Severity | Mitigation |
|---|---|---|
| Unit is actually a different hardware revision ("v6.1" unknown upstream) | High | Before any flash, confirm the label shows `Ver: 6.x`, and read the HWID from the stock firmware header (download TP-Link's official v6 firmware and inspect bytes; no device access needed). It must be `0x07400006`. |
| Stock firmware rejects third-party factory image (TP-Link restrictions on newer stock versions) | Medium | [A] Unknown for v6.1. Document it, and plan the serial/TFTP route as the fallback. |
| Oversized image silently missing, or flashing a stale one | High | The build script asserts presence, size, and sha256 of fresh outputs. |
| Overlay too small, so settings are lost or jffs2 is full | Medium | Keep ≥ 192 KiB overlay headroom as a gate [A threshold]. |
| Bricking | High | Required before Phase 7 or any flash: (1) a 3.3 V USB-UART adapter and soldered or clipped serial access to the board header (location/pinout **not verified**; must be confirmed by photo); (2) a full flash backup (`/dev/mtd*` read, or a SPI programmer with SOIC-8 clip), especially **art** and **u-boot**; (3) the stock TP-Link firmware for v6 on hand. TFTP recovery behaviour of this U-Boot (IP, filename, button) is **unverified** and must not be assumed. |
| EOL software exposure | High | See §2 security limitations. No WAN admin; minimal services. |

No flashing, reboots, TFTP, or router access occurred, and none are planned until you explicitly approve.

## 7. Proposed repository structure

Upstream is never vendored. It is fetched by tag plus verified commit or sha256 into an ignored work dir. VAJRA owns only what is in git.

```
vajraos/
├── README.md
├── upstream.lock            # OPENWRT_TAG, commit SHA, IB/SDK URLs + sha256
├── docs/
│   ├── phase1-research.md   # this file
│   ├── security.md          # EOL limitations (user-facing)
│   └── recovery.md          # Phase 7
├── build/
│   └── Dockerfile           # ubuntu:18.04 pinned by digest; python2.7, gcc-7
├── scripts/
│   ├── fetch-upstream.sh    # download + verify sha256 / git checkout by SHA
│   ├── build.sh             # runs inside container; deterministic package list
│   └── check-image.sh       # asserts files exist, ≤3904 KiB, records sha256
├── config/
│   └── packages.txt         # explicit package list (+/-) for tl-wr740n-v6
├── files/                   # rootfs overlay: branding, /etc/banner, defaults
├── packages/                # VAJRA's own OpenWrt packages (Phase 5+)
├── patches/                 # patches against upstream (empty until needed)
└── out/                     # gitignored: downloads, work trees, images
```

## 8. Phase 2 implementation plan (build environment)

Nothing below touches the router.

1. **WSL host.** Install Ubuntu 24.04 (`wsl --install -d Ubuntu-24.04`), then move its VHD to D: (`wsl --export` / `wsl --import`, or `wsl --manage <distro> --move D:\wsl\ubuntu` if supported). Needs your approval: it changes system state on C:/D:.
2. **Docker inside WSL.** Either enable Docker Desktop's WSL integration for the Ubuntu distro, or install `docker.io` inside Ubuntu. Pick one.
3. **Repo skeleton.** Create the structure in §7 with `.gitignore` (`out/`), `upstream.lock` holding the values in §2, and the first commit.
4. **Container.** Write `build/Dockerfile` (`ubuntu:18.04@sha256:<digest>`) with the 19.07 prereqs (build-essential, python2.7, gawk, unzip, wget, file, libncurses5-dev, zlib1g-dev, rsync, git, …). Build it as a non-root user.
5. **Verify.**
   - `fetch-upstream.sh` downloads the Image Builder and SDK and checks the sha256 values above. In parallel, `git clone` `v19.07.10` and assert `HEAD == d03dc499…`.
   - Inside the container, run `make prereq` or `make defconfig` in the source tree to prove the host passes `prereq-build.mk`.
   - Record tool versions (`gcc`, `python2`, `make`) in `docs/build-env.md`.
6. **Exit criteria.** The container builds reproducibly, upstream hashes verify, and the prereq check passes. No compile of firmware yet; that is Phase 3.

Phase 3 preview: build the **unmodified** `tl-wr740n-v6` with the Image Builder (fast and uses upstream binaries). Run once with the default set to reproduce the size failure, then with a minimal set (no LuCI/ppp/IPv6/opkg) to measure the real size and overlay headroom. A full source build is needed only if kernel or config changes are required.

## Open questions for you
1. Label photo of the router (exact "Ver:" line) and, if you have it, the stock firmware version shown in its web UI (read-only).
2. Do you have, or can you get, a 3.3 V USB-UART adapter and/or a CH341A SPI programmer with a SOIC-8 clip?
3. Do you approve installing Ubuntu 24.04 in WSL2 and placing it on D:?
4. Is IPv6 required? Dropping it saves meaningful flash.
