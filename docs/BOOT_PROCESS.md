# Boot process

## 1. Stock bootloader (not modified by VAJRA)

These facts come from static analysis of U-Boot 1.1.4 (Mar 28 2018), extracted from TP-Link's official V6 firmware. Whether your unit runs this exact build is unknown until the serial banner is read.

1. Power on. U-Boot initialises DRAM and the S27 switch, and reads the MAC from flash `0x1fc00`.
2. `Autobooting in 1 seconds`. Typing **`tpl`** on the serial console stops it (prompt `ap143-2.0>`).
3. `bootcmd=bootm 0x9f020000`: U-Boot parses the TP-Link header at flash `0x20000` and LZMA-decompresses the kernel to its load address. The stock kernel loads at `0x80002000`. VAJRA uses `0x80060000`, the mainline ath79 load address.
4. It jumps to the kernel entry point from the header.

Unknown: whether U-Boot checks the header MD5 before booting. `vajra-fw` always writes a correct one.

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

This method loads VAJRA into RAM only; nothing is written to flash.

1. Connect a 3.3 V serial adapter and stop autoboot with `tpl`.
2. `tftpboot <ram-addr> <vajra-initramfs-image>` over the LAN, then `bootm <ram-addr>`.

A power cycle returns the router to stock firmware.

## 5. Recovery (stock U-Boot)

The consolidated procedures — flash backup, TFTP, serial and SPI-programmer
recovery, and the rehearsal checklist — are in [`RECOVERY.md`](RECOVERY.md).
Key facts: U-Boot fetches `wr740nv6_tp_recovery.bin` from TFTP server `192.168.0.66`,
with the router at `192.168.0.86`, then rewrites only `0x020000–0x3e0000`. The
**trigger** (which button, held when) is unknown and must not be assumed. Never use
TP-Link "up_boot" images for recovery: they contain a bootloader.
