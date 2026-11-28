/* RFC 1321 appendix A.5 test vectors, plus a multi-chunk update check. */
#include <stdio.h>
#include <string.h>

#include "md5.h"

static int hex_eq(const uint8_t d[16], const char *hex)
{
	char s[33];
	for (int i = 0; i < 16; i++)
		sprintf(s + 2 * i, "%02x", d[i]);
	return !strcmp(s, hex);
}

int main(void)
{
	static const struct { const char *in, *out; } v[] = {
		{ "", "d41d8cd98f00b204e9800998ecf8427e" },
		{ "a", "0cc175b9c0f1b6a831c399e269772661" },
		{ "abc", "900150983cd24fb0d6963f7d28e17f72" },
		{ "message digest", "f96b697d7cb7938d525a2f31aaf161d0" },
		{ "abcdefghijklmnopqrstuvwxyz", "c3fcd3d76192e4007dfb496cca67e13b" },
		{ "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789", "d174ab98d277d9f5a5611c2c9f419d9f" },
		{ "12345678901234567890123456789012345678901234567890123456789012345678901234567890", "57edf4a22be3c955ac49da2e2107b67a" },
	};
	int bad = 0;
	uint8_t d[16];
	struct md5 m;

	for (size_t i = 0; i < sizeof v / sizeof v[0]; i++) {
		md5_init(&m);
		md5_update(&m, v[i].in, strlen(v[i].in));
		md5_final(&m, d);
		if (!hex_eq(d, v[i].out)) {
			printf("FAIL md5(\"%s\")\n", v[i].in);
			bad++;
		}
	}
	/* Same 80-byte input fed in uneven pieces must give the same digest. */
	const char *s = v[6].in;
	md5_init(&m);
	md5_update(&m, s, 1);
	md5_update(&m, s + 1, 62);
	md5_update(&m, s + 63, 17);
	md5_final(&m, d);
	if (!hex_eq(d, v[6].out)) {
		printf("FAIL chunked update\n");
		bad++;
	}
	printf(bad ? "md5: %d FAILED\n" : "md5: all vectors pass\n", bad);
	return bad != 0;
}
