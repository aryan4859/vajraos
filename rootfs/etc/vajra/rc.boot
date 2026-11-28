#!/bin/sh
# rc.boot — one-time boot tasks. Run by vajra-init after the mounts (proc, sys,
# dev, tmp) and before services, with a 60 s timeout. Entries appear here as
# their phase lands.

# Runtime dirs on tmpfs: vajra-security writes /tmp/dnsmasq.d/vajra-filter.conf,
# and dnsmasq reads the fragment through vajra-network's conf-dir line.
mkdir -p /tmp/dnsmasq.d

# Phase 8 will apply the firewall here — always before vajra-network enables
# forwarding (vajra-network README: "Load vajra-firewall first in rc.boot").
