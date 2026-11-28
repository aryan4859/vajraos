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

int parse_mac(const char *s, char out[18])
{
	static const char hex[] = "0123456789abcdef";
	if (strlen(s) != 17)
		return -1;
	for (int i = 0; i < 17; i++) {
		char ch = s[i];
		if (i % 3 == 2) {
			if (ch != ':')
				return -1;
			out[i] = ':';
			continue;
		}
		if (ch >= 'A' && ch <= 'F')
			ch = (char)(ch - 'A' + 'a');
		if (!strchr(hex, ch) || !ch)
			return -1;
		out[i] = ch;
	}
	out[17] = '\0';
	return 0;
}

int valid_domain(const char *s)
{
	size_t n = strlen(s), label = 0;
	int labels = 1;
	if (n == 0 || n > 253 || s[0] == '.' || s[n - 1] == '.')
		return 0;
	for (size_t i = 0; i < n; i++) {
		char ch = s[i];
		if (ch == '.') {
			if (label == 0 || s[i - 1] == '-')
				return 0;
			label = 0;
			labels++;
			continue;
		}
		if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-'))
			return 0;
		if (ch == '-' && label == 0)
			return 0;
		if (++label > 63)
			return 0;
	}
	return labels >= 2 && s[n - 1] != '-';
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
