# Hardware: TP-Link TL-WR740N v6 / v6.1

Evidence and confidence levels for every entry: [`PHASE1_FEASIBILITY.md`](PHASE1_FEASIBILITY.md) §1–2.
Status values: **V** = verified, **L** = likely, **U** = unknown.

| Item | Value | Status |
|---|---|---|
| Hardware ID / rev | `0x07400006` / 1 (shared with WR741ND v6) | V |
| Platform | QCA AP143 "Honey Bee" reference design | V |
| SoC | Qualcomm Atheros QCA9533 (revision 1 or 2 is U) | V |
| CPU | MIPS 24Kc, MIPS32r2, **big-endian**, no FPU | V (FPU: L) |
| Clock | 560 MHz, computed from PLL registers at boot | U |
| RAM | 32 MB, detected by U-Boot (`mem=%luM`) | L |
| Flash | 4 MB SPI NOR, memory-mapped at `0x1f000000` (KSEG1 `0x9f000000`); chip model U | V |
| Ethernet | GMAC1 → built-in Atheros S27 switch (`ar8229`), 4 LAN ports; GMAC0 → PHY4 = WAN (MII, 100 Mbit/s) | V |
| Wi-Fi | On-SoC 2.4 GHz 802.11n WMAC at `0x18100000` (ath9k) | V |
| Calibration | ART partition; memory-mapped at `0x1fff1000` | V |
| MAC address | Flash `0x1fc00` (inside U-Boot). LAN = base, WAN = base+1, WLAN = base | V |
| UART | 16550 at `0x18020000`, Linux `ttyS0`, 115200 8N1; PCB header pinout U | V |

## GPIO (active-low)

| GPIO | Function | | GPIO | Function |
|---|---|---|---|---|
| 1 | LED system | | 13 | LED wlan |
| 2 | LED wan (orange) | | 14 | LED lan3 |
| 3 | LED qss | | 15 | LED lan2 |
| 4 | LED wan (green) | | 16 | LED lan1 |
| 11 | LED lan4 | | 12 | Button reset |
| 17 | Button wifi | | | |

These GPIO mappings are V for v6 and L for v6.1. Confirm on the board before relying on them.

## SoC memory map (physical)

| Block | Address |
|---|---|
| DDR controller | `0x18000000` |
| UART | `0x18020000` |
| GPIO / pinmux | `0x18040000` / `0x1804002c` |
| PLL | `0x18050000` |
| Watchdog / reset | `0x18060008` / `0x1806001c` |
| GMAC config (PHY4/switch mux) | `0x18070000` |
| WMAC | `0x18100000` |
| Ethernet MAC 0 / 1 | `0x19000000` / `0x1a000000` |
| SPI controller + flash window | `0x1f000000` |

## Still to confirm on the physical unit
- The label shows "Ver: 6.x".
- The U-Boot banner, SoC revision, flash chip ID, RAM size and erase-block size, all from the serial boot log.
- The UART header location and pinout.
