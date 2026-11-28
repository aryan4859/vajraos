# vajra-firewall

Generates the router's IPv4 netfilter ruleset in `iptables-restore` format from the VAJRA configuration.

```
vajra-firewall [-f /etc/vajra/config] | iptables-restore
```

| Config key | Meaning | Default |
|---|---|---|
| `network.lan.device` | LAN interface | `br-lan` |
| `network.wan.device` | WAN interface | `eth0` |
| `firewall.wan_ping` | `1` answers ICMP echo on WAN (limited to 5/s) | `0` |
| `firewall.forward.<name>` | Port forward `<tcp\|udp>,<wan-port>,<lan-ipv4>,<lan-port>` | none |
| `firewall.block.<name>` | Block a LAN device by MAC (`aa:bb:cc:dd:ee:ff`) from reaching the internet | none |

**Policy:**
- INPUT and FORWARD default to DROP; OUTPUT is ACCEPT.
- INVALID packets are dropped and ESTABLISHED/RELATED traffic is allowed.
- LAN may reach the router and the WAN.
- Blocked MACs are dropped in FORWARD on the LAN interface (used by `vajra-security` for per-device internet blocking).
- On WAN, only DHCP client replies (and ping, if enabled) are accepted.
- Traffic leaving the WAN is masqueraded.

**Fail closed:** if any entry is invalid (bad protocol, port, address, device name, or a duplicate forward), the tool prints nothing and exits 1. A broken configuration can never produce a partial ruleset.

**Known gaps:**
- **IPv6:** there is no IPv6 ruleset. The kernel must be built without IPv6, or with an ip6tables deny-all, until this module supports it (decided in Phase 4).
- **Size decision:** the iptables-legacy vs nftables backend is chosen by flash-size measurement in Phase 8. The generator is the VAJRA part and can emit either.

Tests: `tests/vajra-firewall/test-firewall.sh`. It checks the exact ruleset, kernel acceptance via `iptables-restore --test`, and applying the rules in a network namespace, along with 10 fail-closed cases.
