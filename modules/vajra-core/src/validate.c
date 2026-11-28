#include <arpa/inet.h>
#include <stdlib.h>
#include <string.h>

#include "validate.h"

int valid_ifname(const char *s)
{
	size_t n = strlen(s);
	if (n == 0 || n > 15)
		return 0;
	for (; *s; s++)
		if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') ||
		      *s == '.' || *s == '-' || *s == '_'))
			return 0;
	return 1;
}

int parse_ipv4(const char *s, struct in_addr *out)
{
	return inet_pton(AF_INET, s, out) == 1 ? 0 : -1;
}

int parse_uint(const char *s, unsigned min, unsigned max, unsigned *out)
{
	char *end;
	if (*s < '0' || *s > '9' || strlen(s) > 10)
		return -1;
	unsigned long v = strtoul(s, &end, 10);
	if (*end || v < min || v > max)
		return -1;
	*out = (unsigned)v;
	return 0;
}

unsigned prefix_mask(unsigned prefix)
{
	return prefix ? 0xffffffffu << (32 - prefix) : 0;
}

int mask_to_prefix(struct in_addr mask)
{
	unsigned m = ntohl(mask.s_addr);
	unsigned p = 0;
	while (p < 32 && (m & (0x80000000u >> p)))
		p++;
	return m == prefix_mask(p) ? (int)p : -1;
}
