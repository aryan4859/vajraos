# Boot process

## 1. Stock bootloader (not modified by VAJRA)

These facts come from static analysis of U-Boot 1.1.4 (Mar 28 2018), extracted from TP-Link's official V6 firmware. Whether your unit runs this exact build is unknown until the serial banner is read.

1. Power on. U-Boot initialises DRAM and the S27 switch, and reads the MAC from flash `0x1fc00`.
2. `Autobooting in 1 seconds`. Typing **`tpl`** on the serial console stops it (prompt `ap143-2.0>`).
3. `bootcmd=bootm 0x9f020000`: U-Boot parses the TP-Link header at flash `0x20000` and LZMA-decompresses the kernel to its load address. The stock kernel loads at `0x80002000`. VAJRA uses `0x80060000`, the mainline ath79 load address.
4. It jumps to the kernel entry point from the header.

Unknown: whether U-Boot checks the header MD5 before booting. `vajra-fw` always writes a correct one.

The LZMA kernel stream is LZMA-alone, and stock U-Boot takes its output
bound from the **8-byte uncompressed-size field** in the stream header.
TP-Link's own image carries the real size there (measured: `0x2612f8`);
`kernel/build.sh` patches the same field into VAJRA's streams because
`xz --format=lzma` writes the unknown-size marker instead.
`vajra-fw` refuses kernels without it.

## 2. VAJRA kernel (Phase 4)

- Linux 6.12 LTS with VAJRA's device tree for QCA9533 / TL-WR740N v6.
- The console is `ttyS0,115200`. The root filesystem is squashfs, located through device-tree `fixed-partitions`.

## 3. VAJRA userspace

`/sbin/init` is `vajra-init` ([`modules/vajra-core`](../modules/vajra-core/README.md)). It:

1. Mounts `/proc`, `/sys`, `/dev` (devtmpfs) and `/tmp` (tmpfs, 25% of RAM).
2. Sets the hostname from `/etc/vajra/hostname`.
3. Runs `/etc/vajra/rc.boot`, with a 60 s timeout.
4. Starts and supervises `/etc/vajra/services`, restarting services with backoff and reaping orphans.
5. On `SIGTERM`, `SIGUSR1` or `SIGUSR2` it reboots, halts or powers off: runs `rc.shutdown`, sends TERM then KILL to all processes, syncs, remounts read-only, and calls `reboot(2)`.

## 4. Safe first-boot method (Phase 5, needs approval)

This method loads VAJRA into RAM only; **nothing is written to flash**. A power
cycle returns the router to stock firmware. Every step that touches hardware
needs explicit approval first.

The image is `vajra-ramboot.bin` (built by `packaging/vajra-fw ramboot` from
`kernel-initramfs.lzma`): a TP-Link v1 header whose payload is the kernel with
the root filesystem built in (initramfs), so no rootfs is needed on flash.
Stock U-Boot boots it from RAM the same way it boots a flash kernel: it reads
the header, LZMA-decompresses the kernel to `0x80060000` and jumps to the entry
point (`0x803a8a54` for vajra-0.1, measured from both `vmlinux` builds).

### Pre-flight (host, no hardware)

```sh
cd output/vajra-0.1
sha256sum -c SHA256SUMS                        # artifacts exactly as built
../../packaging/vajra-fw verify vajra-ramboot.bin
../../scripts/tplink-header.py vajra-ramboot.bin
```

(`vajra-fw` is a Linux host tool. On the WSL2/Ubuntu dev host the commands
run as-is; on the Windows host, run them in the dev container:
`docker run --rm -v <repo>:/src -w /src/output/vajra-0.1 vajra-dev:24.04 bash`.)

`verify` must print `kind: RAM-boot`, pass every check, and the sizes from
`vajra-fw ramboot` when the image was built:

```
wrote vajra-ramboot.bin (2082741 bytes; kernel 2082229, entry 0x803a8a54)
RAM boot at 0x80800000: image 0x80800000..0x809fc7b5, decompressed kernel 0x80060000..0x80549952 — no overlap
```

The last line is the safety margin for the session: while U-Boot reads the
compressed image at `0x80800000`, the decompressed kernel grows up from
`0x80060000` and must never reach it. `vajra-fw` refuses to build an image
without that margin.

### Bench session (3.3 V serial adapter, LAN cable, TFTP server)

1. Serial console: `ttyS0`, 115200 8N1, **3.3 V only** ([`HARDWARE.md`](HARDWARE.md)).
   Start a serial log now — the capture is the Phase 5 evidence.
2. Power on. The banner must match the analyzed U-Boot (Mar 28 2018). If it
   differs, stop and re-validate [`PHASE1_FEASIBILITY.md`](PHASE1_FEASIBILITY.md) §5 first.
3. Stop autoboot: type **`tpl`** inside the 1-second window (prompt `ap143-2.0>`).
4. Laptop cabled to a LAN port: static IP and a TFTP server serving
   `vajra-ramboot.bin`, e.g.
   `sudo dnsmasq --no-daemon --enable-tftp --tftp-root=<dir> -u $USER`.
5. Give the router an address on that subnet (any free pair works; these are
   the stock recovery addresses):
   ```
   setenv ipaddr 192.168.0.86
   setenv serverip 192.168.0.66
   ```
6. Load and boot — RAM only, nothing is written:
   ```
   tftpboot 0x80800000 vajra-ramboot.bin
   bootm 0x80800000
   ```

### Expected output

| Stage | What to expect |
|---|---|
| `tftpboot` | `T` retransmit marks if the server is unreachable, then `#` progress and a `Bytes transferred = 2082741` line (the exact image size) |
| `bootm` | kernel decompression (the LZMA stream declares `0x4e9952` uncompressed bytes); on failure U-Boot prints its `LZMA ERROR` form |
| Kernel | `Booting Linux on physical CPU 0x0`, `Linux version 6.12.119 ...`, ath79/QCA9533 device probes on `ttyS0` |
| Init | `vajra-init`: mounts `/proc /sys /dev /tmp`, sets the hostname, runs `rc.boot`, starts `services` |
| Shell | The console service (supervised `/bin/sh`) answers; try `uname -a`, `cat /proc/mounts`, `poweroff` |

`poweroff`/`reboot` from the shell exercises the clean-shutdown path of
`vajra-init`; a plain power cycle restores stock firmware either way.

### Abort criteria

- `bootm` refuses the image or LZMA fails: **power off.** Do not retry with
  different addresses; re-verify the image on the host first.
- Nothing on serial within ~30 s of `bootm`: check the adapter wiring (RX/TX
  swap is the classic), then power off.
- No `tpl` prompt across a few power-ons: check the adapter's voltage levels
  before anything else; do not keep cycling.
- **Never** run `erase`, `cp.b` or any flash write in a Phase 5 session.

### Honest unknowns

- Whether this U-Boot build's `bootm` accepts a TP-Link-headered image at a RAM
  address (the flash path `bootm 0x9f020000` is verified from the stock boot
  command; the RAM path is the same code but unproven until first boot). If
  `bootm 0x80800000` errors out, the image is inert in RAM — power off, no harm
  done.
- The VAJRA LZMA stream ends with an LZMA end-of-stream marker (an `xz`
  behavior; TP-Link's own tool did not emit one). The stock decoder reads the
  patched size field and stops there, so the marker should be ignored — first
  boot will confirm.
- The TFTP file name/path handling of this U-Boot build is unobserved; if
  `tftpboot` cannot find the file, check the server log before assuming a
  router problem.

## 5. Recovery (stock U-Boot)

The consolidated procedures — flash backup, TFTP, serial and SPI-programmer
recovery, and the rehearsal checklist — are in [`RECOVERY.md`](RECOVERY.md).
Key facts: U-Boot fetches `wr740nv6_tp_recovery.bin` from TFTP server `192.168.0.66`,
with the router at `192.168.0.86`, then rewrites only `0x020000–0x3e0000`. The
**trigger** (which button, held when) is unknown and must not be assumed. Never use
TP-Link "up_boot" images for recovery: they contain a bootloader.
