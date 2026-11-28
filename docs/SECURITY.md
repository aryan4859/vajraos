# Security

## Hardware-safety rules (non-negotiable)
- Nothing is flashed automatically. Every hardware step needs explicit owner approval.
- Never write U-Boot (`0x000000–0x020000`) or ART (`0x3f0000–0x400000`).
- Images must pass `packaging/vajra-fw verify`:
  - hw_id `0x07400006`,
  - valid MD5,
  - ≤ `0x3c0000` bytes,
  - no embedded bootloader.
- A successful build is not proof that the image boots. The first boot is RAM-only over serial.

## Firmware security baseline (targets for Phases 8–10)
- No admin services on WAN. The web UI and SSH listen on LAN only.
- No default password: the admin password is set on first login.
- The firewall is default-deny inbound on WAN, with stateful conntrack.
- Services run unprivileged where possible. Service commands are absolute paths with no shell.
- Security updates are tracked against Linux 6.12 LTS (EOL Dec 2028), musl, BusyBox, hostapd and dropbear.

## Known limitations
- **Hardware:** 32 MB RAM and a 3840 KiB image cap limit blocklist sizes, logging, and TLS options for the admin UI.
- **Wi-Fi:** WPA2-PSK is assumed. WPA3/SAE support depends on hostapd fitting the flash budget, which is unknown.
- **Image signing:** the TP-Link header MD5 is an integrity check, not a signature. Signed updates are a Phase 11 item.

## Reporting
Not yet defined (pre-alpha).
