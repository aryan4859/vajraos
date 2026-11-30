#ifndef VAJRA_TPFW_H
#define VAJRA_TPFW_H

/*
 * TP-Link v1 firmware image (512-byte big-endian header + kernel + rootfs).
 * Layout and salted-MD5 scheme: docs/PHASE1_FEASIBILITY.md §5, verified against
 * TP-Link's own TL-WR740N v6 firmware (tests/packaging/test-fw.sh).
 *
 * Two image kinds share the header format:
 *  - flash image:  kernel + rootfs, 0xff-padded to TPFW_MAX_LEN (goes to flash)
 *  - RAM-boot image: kernel only, file ends after the kernel (serial first boot;
 *    stock U-Boot boots it from RAM via `tftpboot` + `bootm`, see
 *    docs/BOOT_PROCESS.md §4)
 */
#include <stddef.h>
#include <stdint.h>

#define TPFW_HDR_LEN     0x200
#define TPFW_VERSION_V1  0x01000000u
#define TPFW_HWID        0x07400006u /* TL-WR740N v6 (also WR741ND v6) */
#define TPFW_HWREV       1u
#define TPFW_MAX_LEN     0x3c0000u   /* region the stock TFTP recovery rewrites */
#define TPFW_ERASE_BLOCK 0x10000u
#define TPFW_KERNEL_LA   0x80060000u /* mainline arch/mips/ath79/Platform */
#define TPFW_RAM_LA      0x80800000u /* RAM-boot load address (docs/RECOVERY.md Path B) */
#define TPFW_RAM_TOP     0x82000000u /* 32 MB DRAM: 0x80000000..0x82000000 */

struct tpfw_hdr {
	uint32_t version, hw_id, hw_rev, region;
	char vendor[25], fw_version[37];
	uint8_t md5sum1[16];
	uint32_t kernel_la, kernel_ep, fw_length;
	uint32_t kernel_ofs, kernel_len, rootfs_ofs, rootfs_len, boot_ofs, boot_len;
};

void tpfw_parse(const uint8_t *img, struct tpfw_hdr *h);

/* Salted MD5 as stored in md5sum1: MD5 over the whole image with md5sum1
 * replaced by a salt chosen by whether the image carries a bootloader. */
void tpfw_md5(const uint8_t *img, size_t len, uint8_t out[16]);

struct tpfw_build {
	const uint8_t *kernel;
	size_t kernel_len;
	const uint8_t *rootfs;
	size_t rootfs_len;
	uint32_t rootfs_ofs, kernel_la, kernel_ep;
	const char *version;
};

/* Flash image: header + kernel + rootfs, 0xff-padded to TPFW_MAX_LEN.
 * Fill img[TPFW_MAX_LEN]. Returns NULL on success or a reason string. */
const char *tpfw_build(const struct tpfw_build *b, uint8_t *img);

/* RAM-boot image: header + kernel only, *out_len bytes, no padding.
 * Refuses unless the decompressed kernel fits DRAM without overlapping the
 * image at TPFW_RAM_LA. img must hold TPFW_HDR_LEN + b->kernel_len bytes. */
const char *tpfw_build_ramboot(const struct tpfw_build *b, uint8_t *img, size_t *out_len);

/* Uncompressed size from the LZMA-alone stream header, or 0 if unknown/-1. */
uint64_t tpfw_lzma_size(const uint8_t *lzma);

/* Check an image is a flashable, bootloader-free WR740N v6 image (flash or
 * RAM-boot kind; prints which, and each check to stdout).
 * Returns the number of failed checks. */
int tpfw_verify(const uint8_t *img, size_t len);

#endif
