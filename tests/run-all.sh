#!/bin/bash
# Runs every test suite. Usage (repo root, needs Docker): tests/run-all.sh
cd "$(dirname "$0")/.." || exit 1
failed=()
for t in tests/toolchain/test-toolchain.sh tests/kernel/test-boot.sh tests/vajra-core/test-init.sh \
         tests/vajra-core/test-config.sh \
         tests/vajra-firewall/test-firewall.sh tests/vajra-network/test-network.sh \
         tests/vajra-security/test-security.sh \
         tests/packaging/test-fw.sh tests/scripts/test-tplink-header.sh; do
	echo "=== $t"
	bash "$t" || failed+=("$t")
done
echo
if [ ${#failed[@]} -eq 0 ]; then echo "ALL SUITES PASS"; else printf "FAILED: %s\n" "${failed[@]}"; exit 1; fi
