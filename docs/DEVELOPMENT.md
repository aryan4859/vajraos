# Development

## Host
- Windows 10/11 with Docker Desktop (WSL2 backend). Ubuntu 24.04 in WSL2 is the target dev host.
- All builds run in pinned containers: `toolchain/dev.Dockerfile` (Ubuntu 24.04 by digest).
- Keep build trees on a Linux filesystem (container volume or WSL ext4), not `/mnt/c` or `/mnt/d`. NTFS breaks case sensitivity and symlinks.
- **Disk:** Docker's disk image currently sits on C:, which has about 9 GB free. Move it to D: before the toolchain and kernel builds: Docker Desktop → Settings → Resources → Advanced → Disk image location.
- **Phase 2 toolchain:** `tests/toolchain/test-toolchain.sh` builds it (binutils/GCC/musl, ~1 h first run, resumable) into the docker volume `vajra-cross`; use it via `toolchain/run-cross.sh <command>`.

## Tests

```sh
tests/vajra-core/test-init.sh   # vajra-init as real PID 1 in a container
tests/packaging/test-fw.sh      # vajra-fw against TP-Link's genuine firmware
```

Every new module adds a `tests/<module>/` script. Each test prints PASS/FAIL per check and exits non-zero on failure.

## Code conventions
- C11, `-Wall -Wextra -Werror`, no dependencies beyond libc unless justified in the module README.
- Validate all external input: config files, network data, image files.
- Keep comments for the *why*. Document file formats in the module README.

## Phase plan

| Phase | Deliverable | Exit criteria |
|---|---|---|
| 1 | Hardware research | Done: `docs/PHASE1_FEASIBILITY.md` |
| 2 | Cross toolchain (`toolchain/`): binutils, GCC 14, musl 1.2.6, Linux 6.12 headers, `mips-linux-musl` | Static binary runs under `qemu-mips -cpu 24Kc` |
| 3 | Minimal rootfs (`rootfs/`, `vajra-init`, BusyBox) | Boots to a shell under QEMU malta (big-endian) |
| 4 | Kernel (`kernel/`): config + QCA9533 device tree | Builds; measured size fits the budget |
| 5 | First image (`packaging/`) | `vajra-fw verify` passes; RAM boot over serial (approval) |
| 6 | Ethernet / switch / WAN | Traffic on LAN and WAN |
| 7 | Wi-Fi (ath9k + hostapd) | WPA2 AP with calibration read from ART |
| 8 | Network and firewall services | NAT, DHCP, DNS, firewall rules tested |
| 9 | Admin API + web UI | Authenticated, LAN-only, within budget |
| 10 | Security features | DNS filtering, device visibility, policies |
| 11 | Validation and recovery | Recovery rehearsed (approval) |
