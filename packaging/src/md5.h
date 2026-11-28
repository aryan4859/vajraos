#ifndef VAJRA_MD5_H
#define VAJRA_MD5_H

#include <stddef.h>
#include <stdint.h>

/* MD5 (RFC 1321). Used only for the TP-Link header integrity field, not for security. */
struct md5 {
	uint32_t s[4];
	uint64_t len;
	uint8_t buf[64];
};

void md5_init(struct md5 *m);
void md5_update(struct md5 *m, const void *data, size_t n);
void md5_final(struct md5 *m, uint8_t out[16]);

#endif
