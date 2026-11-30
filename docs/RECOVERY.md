# Recovery and flash backup (Phase 11)

Procedures for returning a TL-WR740N v6 to stock firmware, or repairing it, while
keeping U-Boot and ART intact. Facts and confidence levels come from
[`PHASE1_FEASIBILITY.md`](PHASE1_FEASIBILITY.md) §5–6; nothing here is rehearsed on
hardware yet. **Every step that touches hardware needs explicit approval first.**

## Why recovery is always possible

- VAJRA images are ≤ `0x3c0000` bytes, carry hardware ID `0x07400006` and a correct
  salted MD5, and never contain a bootloader ([`packaging/vajra-fw`](../packaging) refuses
  anything else).
- Stock U-Boot recovery only erases `0x020000–0x3e0000` — it cannot reach U-Boot
  (`0x0–0x20000`) or ART (`0x3f0000+`).
- Therefore the stock TFTP recovery can always re-install stock firmware over a VAJRA
  image, as long as the bootloader itself is intact. No VAJRA step writes that region.

## 0. Full flash backup (before any hardware work)

**Prerequisite:** a 3.3 V SPI programmer with a SOIC-8 clip (CH341A recommended).
The dump is per-unit property: the MAC address (flash `0x1fc00`) and the Wi-Fi
calibration (`0x3f0000+`, ART) exist nowhere else.

1. Clip onto the SPI NOR chip (chip model is still U until the serial boot log).
2. Read the full 4 MB **twice**; compare hashes; read again if they differ.
3. Store the dump and its checksum off the machine that made it.
4. This backup is also the last-resort restore image (Path C).

## Path A — stock U-Boot TFTP recovery (no disassembly)

Verified behavior: the router takes `192.168.0.86`, requests the file
**`wr740nv6_tp_recovery.bin`** (filename LIKELY, not yet observed) from server
`192.168.0.66`, checks the product ID, then erases and rewrites only
`0x020000–0x3e0000`.

1. Use a **stripped stock image** — never an "up_boot" image (verified: those embed a
   U-Boot at `+0x200` and would rewrite the bootloader region). Inspect it first with
   `scripts/tplink-header.py` to confirm the fields and the absence of a bootloader.
2. Laptop: static IP `192.168.0.66`, TFTP server serving the renamed image.
3. Power the router with the recovery trigger — **trigger still UNKNOWN** (the
   `is_auto_upload_firmware` code path exists; which button, held how long, is not).
   Determine it on the bench with the serial console attached before ever relying on
   this path, then record the exact procedure here.
4. The router flashes and reboots. Factory-reset to defaults.

## Path B — serial console (adapter required in every scenario)

`ttyS0`, 115200 8N1, 3.3 V only ([`HARDWARE.md`](HARDWARE.md); header pinout U).

- **RAM-only test boot** (no flash write; a power cycle returns to stock):
  stop autoboot by typing `tpl` in the 1-second window, then
  `tftpboot 0x80800000 vajra-ramboot.bin` and `bootm 0x80800000`. Pre-flight
  checks, expected output and abort criteria:
  [`BOOT_PROCESS.md`](BOOT_PROCESS.md) §4.
- **Manual re-flash of stock firmware**:
  ```
  erase 0x9f020000 +3c0000
  tftpboot 0x80800000 wr740nv6_stock.bin
  cp.b 0x80800000 0x9f020000 <exact image size>
  reset
  ```
  `cp.b` copies exactly `<image size>` bytes; `erase` bounds are the verified recovery
  range. Never copy below `0x9f020000` or past `0x9f3e0000`: U-Boot, MAC and ART are
  outside it and stay untouched.

## Path C — SPI programmer (last resort)

Only if the bootloader itself is damaged (which no VAJRA operation does). Write the
Path 0 backup back to the chip: that restores the exact per-unit contents — U-Boot,
MAC, firmware, config block and ART. Never write an image downloaded from the
internet: its U-Boot, MAC and ART would belong to someone else's router, and the
calibration would not match your unit's radio.

## Verification checklist before rehearsal (hardware, with approval)

| Item | How |
|---|---|
| Serial adapter works; boot banner matches the analyzed U-Boot (Mar 28 2018) | Read the boot log; if different, re-validate [`PHASE1_FEASIBILITY.md`](PHASE1_FEASIBILITY.md) §5 |
| Flash chip model and erase-block size | Boot log |
| Full flash backup made and verified | Path 0 |
| TFTP recovery trigger | Serial attached; try button/timing combos at power-on; record the one that works |
| Rehearsal | Restore stock over a test VAJRA image, then back — with approval |

Exit criteria (phase plan): recovery rehearsed with approval.
