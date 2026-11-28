# vajra-network

Configures the LAN and WAN from the VAJRA configuration, talking to the kernel directly over rtnetlink in C. It does not depend on iproute2.

```
vajra-network [-f /etc/vajra/config] check          # validate only
vajra-network [-f /etc/vajra/config] apply          # bridge, ports, addresses, route, forwarding
vajra-network [-f /etc/vajra/config] dnsmasq-conf   # DHCP/DNS server config on stdout
vajra-dhcp-hook <event>                             # udhcpc -s script (symlink to vajra-network)
```

| Key | Meaning | Default |
|---|---|---|
| `network.lan.device` | LAN bridge name | `br-lan` |
| `network.lan.ports` | Space-separated bridge members (max 8) | none |
| `network.lan.ipaddr` / `prefix` | Router LAN address, prefix 8–30 | `192.168.1.1` / `24` |
| `network.wan.device` | WAN interface | `eth0` |
| `network.wan.proto` | `dhcp` or `static` | `dhcp` |
| `network.wan.ipaddr` / `prefix` / `gateway` | Static WAN (all required) | none |
| `network.dns` | Upstream DNS servers, IPv4, max 4 (required for static WAN) | from the DHCP lease |
| `dhcp.start` / `limit` / `lease` | LAN DHCP pool as host offsets; lease e.g. `12h` | `100` / `150` / `12h` |

**Safety rules:**
- **Validate before change:** the whole configuration is checked first. That includes LAN/WAN subnet overlap, the gateway being inside the WAN subnet, the DHCP pool fitting the subnet and excluding the router, and every device existing. If anything fails, nothing changes.
- **Gentle re-apply:** applying again is idempotent and only removes addresses that differ from the config, so admin sessions survive.
- **Forwarding is enabled last.** Load `vajra-firewall` first in `rc.boot`.
- **DHCP hook input is untrusted:** a malformed lease is rejected without touching the interface, and invalid DNS entries are dropped.
- **DNS:** the hook writes upstream servers to `/tmp/resolv.conf.wan`, which dnsmasq reads in DHCP mode.

**Gaps:**
- IPv4 only.
- No PPPoE yet.
- The switch, VLAN and Wi-Fi interfaces come in Phases 6–7.

Tests: `tests/vajra-network/test-network.sh` (34 checks: validation, dnsmasq `--test`, apply on veth interfaces, DHCP hook).
