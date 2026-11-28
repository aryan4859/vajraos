#!/bin/bash
# Tests vajra-config (store + CLI). Usage (repo root, needs Docker): tests/vajra-core/test-config.sh
set -uo pipefail
export MSYS_NO_PATHCONV=1
ROOT=$(cd "$(dirname "$0")/../.." && { pwd -W 2>/dev/null || pwd; })
IMG=vajra-dev:24.04

docker build -q -t $IMG -f "$ROOT/toolchain/dev.Dockerfile" "$ROOT/toolchain" >/dev/null || exit 1
exec docker run --rm -v "$ROOT:/src" -w /src $IMG bash -uo pipefail -c '
fail=0
t() { if eval "$2"; then echo "PASS $1"; else echo "FAIL $1"; fail=1; fi; }
make -s -C modules/vajra-core vajra-config CC=musl-gcc || { echo "FAIL build"; exit 1; }
VC="modules/vajra-core/vajra-config -f /tmp/cfg"
rm -f /tmp/cfg*

t "get on missing file -> not found"  "$VC get a.b; [ \$? -eq 1 ]"
t "set + get"                         "$VC set network.lan.device br-lan && [ \"\$($VC get network.lan.device)\" = br-lan ]"
t "overwrite keeps one entry"         "$VC set network.lan.device br0 && [ \$(grep -c ^network.lan.device= /tmp/cfg) -eq 1 ] && [ \"\$($VC get network.lan.device)\" = br0 ]"
t "value with spaces and ="           "$VC set wifi.ssid \"my net=1\" && [ \"\$($VC get wifi.ssid)\" = \"my net=1\" ]"
t "empty value allowed"               "$VC set x.empty \"\" && $VC get x.empty >/dev/null"
t "file mode 0600"                    "[ \$(stat -c %a /tmp/cfg) = 600 ]"
t "no temp file left behind"          "[ ! -e /tmp/cfg.tmp ]"
t "rejects uppercase key"             "$VC set Bad.Key v 2>/dev/null; [ \$? -eq 2 ]"
t "rejects empty segment"             "$VC set a..b v 2>/dev/null; [ \$? -eq 2 ]"
t "rejects key > 63 chars"            "$VC set \$(printf a%.0s {1..64}) v 2>/dev/null; [ \$? -eq 2 ]"
t "rejects newline in value"          "$VC set a.b \"\$(printf \"x\\ny\")\" 2>/dev/null; [ \$? -eq 2 ]"
t "rejects value > 255 chars"         "$VC set a.b \$(printf v%.0s {1..256}) 2>/dev/null; [ \$? -eq 2 ]"
t "rejected set leaves file intact"   "[ \"\$($VC get network.lan.device)\" = br0 ]"
t "unset"                             "$VC unset wifi.ssid && ! $VC get wifi.ssid >/dev/null"
t "unset missing -> 1"                "$VC unset no.such; [ \$? -eq 1 ]"
printf "good.key=1\nBAD LINE\ndup.key=old\nno_equals\ndup.key=new\n" > /tmp/cfg2
t "corrupt lines skipped with warning" "[ \$(modules/vajra-core/vajra-config -f /tmp/cfg2 show 2>&1 >/dev/null | grep -c invalid) -eq 2 ]"
t "duplicate key: last wins"          "[ \"\$(modules/vajra-core/vajra-config -f /tmp/cfg2 get dup.key 2>/dev/null)\" = new ]"
t "unwritable dir -> I/O error 3"     "modules/vajra-core/vajra-config -f /nonexistent/dir/cfg set a.b c 2>/dev/null; [ \$? -eq 3 ]"

[ $fail -eq 0 ] && echo "ALL PASS" || echo "SOME FAILED"
exit $fail'
