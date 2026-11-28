# Architecture

```
                 VAJRA
       Independent Router Firmware
                       |
       +---------------+---------------+
       |               |               |
    VAJRA Core     VAJRA Network   VAJRA Security
       |               |               |
    Init system     Ethernet         Firewall
    Process mgmt    Wi-Fi            DNS filtering
    Configuration   DHCP             Device tracking
                    Routing          Access control
       |               |               |
       +---------------+---------------+
                       |
                Linux Kernel
                       |
                Hardware Drivers
                       |
              Qualcomm QCA9533
                       |
                TP-Link WR740N
```

## Components

| Component | Directory | Responsibility | State |
|---|---|---|---|
| VAJRA Kernel | `kernel/` | Linux 6.12 LTS config, VAJRA device tree, patches | Built and measured: console-first 6.12.119, `kernel.lzma` 1.31 MB + 979 KB rootfs inside the 3.75 MB budget |
| VAJRA Core | `modules/vajra-core/` | PID 1 (`vajra-init`), supervision, logging, configuration | `vajra-init` + `vajra-config` done (host-tested) |
| VAJRA Network | `modules/vajra-network/` | Interfaces, bridge, switch, Wi-Fi, routing, DHCP, DNS | LAN/WAN logic done (host-tested); switch, VLAN, Wi-Fi in Phases 6–7 |
| VAJRA Firewall | `modules/vajra-firewall/` | Netfilter rules, NAT, connection tracking | Ruleset generator done (host-tested) |
| VAJRA Security | `modules/vajra-security/` | DNS filtering, device visibility, access policies | DNS filter + device list done (host-tested) |
| VAJRA Control | `modules/vajra-control/`, `web/` | Admin API and lightweight web UI (LAN-only, authenticated) | Not started |
| VAJRA Build | `toolchain/`, `scripts/`, `packaging/` | Cross toolchain, rootfs and image generation, validation | `vajra-fw` done; cross toolchain in progress |

## Design rules
- **Language:** C11 for VAJRA modules, built against musl and statically linked where that saves flash.
- **No shell in the control path:** services are exec'd directly with absolute paths.
- **Budget-driven:** every component reports its flash and RAM cost. The image must stay ≤ `0x3c0000` bytes, with ≥ 8 MB RAM free after boot.
- **Third-party code:** only individual upstream projects (the kernel, musl, BusyBox, hostapd, and so on), never a firmware distribution.
- **Testing:** every module ships a test that runs on the host (in a container, and under QEMU MIPS once the toolchain exists).
