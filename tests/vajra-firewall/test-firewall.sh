#!/bin/bash
# Tests vajra-firewall: exact ruleset, kernel acceptance (iptables-restore --test), fail-closed behaviour.
# Usage (repo root, needs Docker): tests/vajra-firewall/test-firewall.sh
set -uo pipefail
export MSYS_NO_PATHCONV=1
ROOT=$(cd "$(dirname "$0")/../.." && { pwd -W 2>/dev/null || pwd; })
IMG=vajra-dev:24.04

docker build -q -t $IMG -f "$ROOT/toolchain/dev.Dockerfile" "$ROOT/toolchain" >/dev/null || exit 1
# NET_ADMIN only inside the container's own network namespace; the host firewall is untouched.
exec docker run --rm --cap-add NET_ADMIN -v "$ROOT:/src" -w /src $IMG bash -uo pipefail -c '
fail=0
pass() { echo "PASS $1"; }
bad()  { echo "FAIL $1"; fail=1; }
make -s -C modules/vajra-firewall clean vajra-firewall CC=musl-gcc || { echo "FAIL build"; exit 1; }
FW=modules/vajra-firewall/vajra-firewall
D=tests/vajra-firewall

$FW -f $D/basic.conf > /tmp/basic.rules && diff -u $D/basic.expected /tmp/basic.rules && pass "ruleset matches expected" || bad "ruleset differs"
iptables-restore --test < /tmp/basic.rules && pass "kernel accepts ruleset (iptables-restore --test)" || bad "iptables-restore rejected ruleset"

# Defaults with an empty config: deny-by-default, no WAN ping, NAT on eth0.
: > /tmp/empty.conf
out=$($FW -f /tmp/empty.conf)
grep -q "^:INPUT DROP" <<<"$out" && grep -q "^:FORWARD DROP" <<<"$out" && pass "default policy DROP" || bad "default policy"
! grep -q icmp <<<"$out" && pass "WAN ping off by default" || bad "ping default"
grep -q -- "-A INPUT -i br-lan -j ACCEPT" <<<"$out" && grep -q -- "-o eth0 -j MASQUERADE" <<<"$out" && pass "default devices br-lan/eth0" || bad "default devices"
iptables-restore --test <<<"$out" && pass "kernel accepts default ruleset" || bad "default ruleset rejected"
iptables-restore < /tmp/basic.rules && iptables -S INPUT | grep -q "^-P INPUT DROP" && pass "ruleset applies in a network namespace" || bad "apply"

# Fail closed: each bad config must print nothing and exit 1.
closed() {
	printf "%s\n" "$2" > /tmp/bad.conf
	out=$($FW -f /tmp/bad.conf 2>/dev/null); rc=$?
	[ $rc -eq 1 ] && [ -z "$out" ] && pass "fails closed: $1" || bad "not closed: $1 (rc=$rc)"
}
closed "bad protocol"          "firewall.forward.x=icmp,80,192.168.1.2,80"
closed "port 0"                "firewall.forward.x=tcp,0,192.168.1.2,80"
closed "port 65536"            "firewall.forward.x=tcp,80,192.168.1.2,65536"
closed "hostname instead of IP" "firewall.forward.x=tcp,80,evil.example,80"
closed "rule injection in IP"  "firewall.forward.x=tcp,80,1.2.3.4 -j ACCEPT,80"
closed "extra field"           "firewall.forward.x=tcp,80,192.168.1.2,80,9"
closed "duplicate WAN port"    "$(printf "firewall.forward.a=tcp,80,192.168.1.2,80\nfirewall.forward.b=tcp,80,192.168.1.3,80")"
closed "injection in device"   "network.wan.device=eth0 -j ACCEPT"
closed "LAN == WAN"            "$(printf "network.lan.device=eth0\nnetwork.wan.device=eth0")"
closed "wan_ping not 0/1"      "firewall.wan_ping=yes"
closed "bad MAC"               "firewall.block.kid=aa:bb:cc:dd:ee"
closed "MAC injection"         "firewall.block.kid=aa:bb:cc:dd:ee:ff -j ACCEPT"
# Device blocking (access control).
printf "firewall.block.kid=AA:BB:CC:DD:EE:01\n" > /tmp/blk.conf
out=$($FW -f /tmp/blk.conf)
grep -q -- "-A FORWARD -i br-lan -m mac --mac-source aa:bb:cc:dd:ee:01 -j DROP" <<<"$out" && pass "MAC block rule (normalised lowercase)" || bad "MAC block rule"
[ "$(grep -n -- "--mac-source" <<<"$out" | cut -d: -f1)" -lt "$(grep -n -- "-A FORWARD -m conntrack --ctstate RELATED" <<<"$out" | cut -d: -f1)" ] && pass "MAC block precedes ESTABLISHED accept" || bad "MAC block order"
iptables-restore --test <<<"$out" && pass "kernel accepts MAC block ruleset" || bad "MAC block ruleset rejected"
# Same port on different protocols is legitimate.
printf "firewall.forward.a=tcp,53,192.168.1.2,53\nfirewall.forward.b=udp,53,192.168.1.2,53\n" > /tmp/ok.conf
$FW -f /tmp/ok.conf >/dev/null && pass "tcp and udp may share a port" || bad "tcp/udp same port rejected"

[ $fail -eq 0 ] && echo "ALL PASS" || echo "SOME FAILED"
exit $fail'
