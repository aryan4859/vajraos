#ifndef VAJRA_VALIDATE_H
#define VAJRA_VALIDATE_H

/* Validation of untrusted strings (config values, DHCP data). */
#include <netinet/in.h>

/* Linux interface name: 1..15 chars of [A-Za-z0-9._-]. */
int valid_ifname(const char *s);
/* Canonical dotted-quad IPv4 only. Returns 0 on success. */
int parse_ipv4(const char *s, struct in_addr *out);
/* Decimal integer in [min, max]. Returns 0 on success. */
int parse_uint(const char *s, unsigned min, unsigned max, unsigned *out);
/* MAC "aa:bb:cc:dd:ee:ff" (any case) -> lowercase in out[18]. Returns 0 on success. */
int parse_mac(const char *s, char out[18]);
/* DNS name: lowercase labels of [a-z0-9-] (1..63, no edge '-'), >= 2 labels, <= 253 chars. */
int valid_domain(const char *s);
/* Netmask -> prefix length; -1 if not a contiguous mask. */
int mask_to_prefix(struct in_addr mask);
/* Host-order netmask for a prefix length 0..32. */
unsigned prefix_mask(unsigned prefix);

#endif
