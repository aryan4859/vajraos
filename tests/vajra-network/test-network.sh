#!/bin/bash
# Tests vajra-network: validation, dnsmasq config, rtnetlink apply, DHCP hook.
# Usage (repo root, needs Docker): tests/vajra-network/test-network.sh
set -uo pipefail
export MSYS_NO_PATHCONV=1
ROOT=$(cd "$(dirname "$0")/../.." && { pwd -W 2>/dev/null || pwd; })
IMG=vajra-dev:24.04

docker build -q -t $IMG -f "$ROOT/toolchain/dev.Dockerfile" "$ROOT/toolchain" >/dev/null || exit 1
# --privileged is needed only to write /proc/sys/net/ipv4/ip_forward; the container keeps
# its own network namespace, so the host network is never touched.
exec docker run --rm --privileged -v "$ROOT:/src" -w /src $IMG bash -uo pipefail -c '
fail=0
pass() { echo "PASS $1"; }
bad()  { echo "FAIL $1"; fail=1; }
make -s -C modules/vajra-network clean vajra-network CC=musl-gcc || { echo "FAIL build"; exit 1; }
NW=$PWD/modules/vajra-network/vajra-network
D=tests/vajra-network
ln -sf $NW /tmp/vajra-dhcp-hook; HOOK=/tmp/vajra-dhcp-hook

# --- dnsmasq config ---
$NW -f $D/static.conf dnsmasq-conf > /tmp/d.conf && diff -u $D/static.dnsmasq.expected /tmp/d.conf && pass "dnsmasq config matches expected" || bad "dnsmasq config"
mkdir -p /tmp/dnsmasq.d   # created by rc.boot on the router
dnsmasq --test -C /tmp/d.conf 2>&1 | grep -q "syntax check OK" && pass "dnsmasq accepts config (--test)" || bad "dnsmasq rejected config"
: > /tmp/empty.conf
$NW -f /tmp/empty.conf dnsmasq-conf | grep -q "^resolv-file=/tmp/resolv.conf.wan" && pass "DHCP WAN default uses resolv file from hook" || bad "default dnsmasq"

# --- validation fails closed (nothing printed, exit 1) ---
closed() {
	{ cat $D/static.conf; printf "%s\n" "$2"; } > /tmp/bad.conf
	out=$($NW -f /tmp/bad.conf dnsmasq-conf 2>/dev/null); rc=$?
	[ $rc -eq 1 ] && [ -z "$out" ] && pass "rejects: $1" || bad "accepted: $1"
}
closed "LAN/WAN overlap"          "network.wan.ipaddr=192.168.1.2"
closed "gateway outside subnet"   "network.wan.gateway=198.51.100.1"
closed "gateway == WAN address"   "network.wan.gateway=203.0.113.2"
closed "LAN prefix 31"            "network.lan.prefix=31"
closed "LAN address is network"   "network.lan.ipaddr=192.168.1.0"
closed "WAN device as LAN port"   "network.lan.ports=lan1 wan0"
closed "bad port name"            "network.lan.ports=lan1;reboot"
closed "unknown WAN proto"        "network.wan.proto=pppoe"
closed "static without gateway"   "network.wan.gateway="
closed "DHCP range past subnet"   "dhcp.limit=200"
closed "DHCP range has router"    "dhcp.start=1"
closed "bad lease"                "dhcp.lease=12x"
closed "bad DNS entry"            "network.dns=1.1.1.1 dns.example"

# --- apply via rtnetlink on veth interfaces ---
ip link add lan1 type veth peer name lan1p
ip link add lan2 type veth peer name lan2p
ip link add wan0 type veth peer name wan0p
ip link set wan0p up
echo 0 > /proc/sys/net/ipv4/ip_forward

{ cat $D/static.conf; echo "network.lan.ports=lan1 missing9"; } > /tmp/missing.conf
$NW -f /tmp/missing.conf apply 2>/dev/null; rc=$?
[ $rc -ne 0 ] && ! ip link show br-lan >/dev/null 2>&1 && pass "missing port: fails before changing anything" || bad "missing port changed state"

$NW -f $D/static.conf apply && pass "apply succeeds" || bad "apply failed"
ip -d link show br-lan | grep -q "bridge " && pass "br-lan is a bridge" || bad "no bridge"
ip link show lan1 | grep -q "master br-lan" && ip link show lan2 | grep -q "master br-lan" && pass "ports enslaved to br-lan" || bad "ports not enslaved"
ip -4 addr show br-lan | grep -q "inet 192.168.1.1/24" && pass "LAN address 192.168.1.1/24" || bad "LAN address"
ip -4 addr show wan0 | grep -q "inet 203.0.113.2/24" && pass "WAN address 203.0.113.2/24" || bad "WAN address"
ip route show default | grep -q "via 203.0.113.1 dev wan0" && pass "default route via 203.0.113.1" || bad "default route"
[ "$(cat /proc/sys/net/ipv4/ip_forward)" = 1 ] && pass "IPv4 forwarding enabled" || bad "forwarding"

$NW -f $D/static.conf apply && [ $(ip -4 addr show br-lan | grep -c inet) -eq 1 ] && [ $(ip route show default | wc -l) -eq 1 ] && pass "re-apply is idempotent" || bad "re-apply"
ip addr add 10.9.9.9/24 dev br-lan
$NW -f $D/static.conf apply && ! ip -4 addr show br-lan | grep -q 10.9.9.9 && pass "stale LAN address removed" || bad "stale address kept"

# --- DHCP hook (env = untrusted lease data) ---
interface=wan0 ip=198.51.100.7 subnet=255.255.255.0 router="198.51.100.1 198.51.100.254" dns="198.51.100.53 bad;dns 8.8.8.8" $HOOK bound
ip -4 addr show wan0 | grep -q "inet 198.51.100.7/24" && ! ip -4 addr show wan0 | grep -q 203.0.113.2 && pass "hook bound: lease address replaces old" || bad "hook address"
ip route show default | grep -q "via 198.51.100.1 dev wan0" && pass "hook bound: default route from first router" || bad "hook route"
[ "$(cat /tmp/resolv.conf.wan)" = "$(printf "nameserver 198.51.100.53\nnameserver 8.8.8.8")" ] && pass "hook bound: resolv file, invalid DNS dropped" || bad "hook resolv: $(cat /tmp/resolv.conf.wan)"
interface=wan0 ip="1.2.3.4; reboot" subnet=255.255.255.0 $HOOK bound 2>/dev/null; rc=$?
[ $rc -ne 0 ] && ip -4 addr show wan0 | grep -q 198.51.100.7 && pass "hook rejects malformed lease, keeps state" || bad "malformed lease"
interface=wan0 ip=198.51.100.8 subnet=255.0.255.0 $HOOK bound 2>/dev/null; rc=$?
[ $rc -ne 0 ] && pass "hook rejects non-contiguous netmask" || bad "netmask"
interface="wan0 x" ip=1.2.3.4 subnet=255.255.255.0 $HOOK bound 2>/dev/null; [ $? -ne 0 ] && pass "hook rejects bad interface name" || bad "interface"
interface=wan0 $HOOK deconfig && ! ip -4 addr show wan0 | grep -q inet && [ ! -e /tmp/resolv.conf.wan ] && pass "hook deconfig: address and resolv removed" || bad "deconfig"
interface=wan0 $HOOK leasefail && pass "hook leasefail: no-op" || bad "leasefail"

[ $fail -eq 0 ] && echo "ALL PASS" || echo "SOME FAILED"
exit $fail'
