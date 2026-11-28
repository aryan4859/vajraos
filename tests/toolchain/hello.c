/* Phase 2 toolchain exit test. Proves three things at once:
 *   musl headers and kernel UAPI headers live in one sysroot (both includes),
 *   the result is runnable on a 24Kc core under qemu-mips,
 *   and stdio works over musl's syscall layer.
 */
#include <stdio.h>
#include <linux/if_link.h>

int main(void)
{
	printf("hello vajra: IFLA_IFNAME=%d\n", IFLA_IFNAME);
	return 0;
}
