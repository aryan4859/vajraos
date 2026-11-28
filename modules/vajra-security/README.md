# vajra-security

DNS filtering and connected-device visibility. Per-device internet blocking lives in `vajra-firewall` (`firewall.block.<name>=<mac>`).

```
vajra-security [-f CONFIG] dns-filter [-b /etc/vajra/blocklist] > /tmp/dnsmasq.d/vajra-filter.conf
vajra-security [-f CONFIG] devices [-l /tmp/dhcp.leases] [-a /proc/net/arp]   # JSON
```

## DNS filtering
| Key | Meaning |
|---|---|
| `security.dns_filter` | `1` enables filtering (default `0`) |
| `security.block.<name>` | Block a domain and all its subdomains |
| `security.allow.<name>` | Exception inside a blocked domain |

- **Blocklist file:** one domain per line, or hosts format (`0.0.0.0 domain`). Third-party lists are untrusted: invalid lines are skipped and counted. Names are lowercased, deduplicated and sorted. The list is capped at **20,000 domains** because the router has 32 MB RAM.
- **Config entries are ours,** so an invalid one fails the whole run with no output.
- **Output:**
  - `address=/domain/` answers NXDOMAIN for that domain and its subdomains.
  - `server=/allowed/#` lets an allow-listed name resolve normally; the longest match wins in dnsmasq.
- dnsmasq loads the fragment through the `conf-dir=/tmp/dnsmasq.d,*.conf` line written by `vajra-network`.

## Devices
- **Sources:** the dnsmasq lease file merged with the kernel ARP table, LAN interface only.
- **Online:** a device counts as online when its ARP entry is complete. Static-IP devices without a lease still appear while they're online.
- **Hostnames come from clients and are untrusted.** They are cut to 63 characters and JSON-escaped, so the output is always valid ASCII JSON.

```json
[{"mac":"aa:bb:cc:dd:ee:01","ip":"192.168.1.100","hostname":"laptop","lease_expires":1767225600,"online":true}]
```

Tests: `tests/vajra-security/test-security.sh` (19 checks, including live resolution through dnsmasq with a fake upstream).
