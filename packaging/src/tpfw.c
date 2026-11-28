#include <stdio.h>
#include <string.h>

#include "md5.h"
#include "tpfw.h"

/* Header field offsets (all integers big-endian). */
enum {
	O_VERSION = 0x00, O_VENDOR = 0x04, O_FWVER = 0x1c, O_HWID = 0x40, O_HWREV = 0x44,
	O_REGION = 0x48, O_MD5SUM1 = 0x4c, O_KERNEL_LA = 0x74, O_KERNEL_EP = 0x78,
	O_FW_LENGTH = 0x7c, O_KERNEL_OFS = 0x80, O_KERNEL_LEN = 0x84, O_ROOTFS_OFS = 0x88,
	O_ROOTFS_LEN = 0x8c, O_BOOT_OFS = 0x90, O_BOOT_LEN = 0x94,
};

static const uint8_t salt_normal[16] = {
	0xdc, 0xd7, 0x3a, 0xa5, 0xc3, 0x95, 0x98, 0xfb, 0xdd, 0xf9, 0xe7, 0xf4, 0x0e, 0xae, 0x47, 0x38,
};
static const uint8_t salt_boot[16] = {
	0x8c, 0xef, 0x33, 0x5b, 0xd5, 0xc5, 0xce, 0xfa, 0xa7, 0x9c, 0x28, 0xda, 0xb2, 0xe9, 0x0f, 0x42,
};

static uint32_t get32(const uint8_t *p)
{
	return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}

static void put32(uint8_t *p, uint32_t v)
{
	p[0] = v >> 24;
	p[1] = v >> 16;
	p[2] = v >> 8;
	p[3] = v;
}

void tpfw_parse(const uint8_t *img, struct tpfw_hdr *h)
{
	h->version = get32(img + O_VERSION);
	memcpy(h->vendor, img + O_VENDOR, 24);
	h->vendor[24] = '\0';
	memcpy(h->fw_version, img + O_FWVER, 36);
	h->fw_version[36] = '\0';
	h->hw_id = get32(img + O_HWID);
	h->hw_rev = get32(img + O_HWREV);
	h->region = get32(img + O_REGION);
	memcpy(h->md5sum1, img + O_MD5SUM1, 16);
	h->kernel_la = get32(img + O_KERNEL_LA);
	h->kernel_ep = get32(img + O_KERNEL_EP);
	h->fw_length = get32(img + O_FW_LENGTH);
	h->kernel_ofs = get32(img + O_KERNEL_OFS);
	h->kernel_len = get32(img + O_KERNEL_LEN);
	h->rootfs_ofs = get32(img + O_ROOTFS_OFS);
	h->rootfs_len = get32(img + O_ROOTFS_LEN);
	h->boot_ofs = get32(img + O_BOOT_OFS);
	h->boot_len = get32(img + O_BOOT_LEN);
}

void tpfw_md5(const uint8_t *img, size_t len, uint8_t out[16])
{
	struct md5 m;

	md5_init(&m);
	md5_update(&m, img, O_MD5SUM1);
	md5_update(&m, get32(img + O_BOOT_LEN) ? salt_boot : salt_normal, 16);
	md5_update(&m, img + O_MD5SUM1 + 16, len - O_MD5SUM1 - 16);
	md5_final(&m, out);
}

/* LZMA-alone streams from `lzma -9`/xz --format=lzma start with properties byte 0x5d (lc=3 lp=0 pb=2).
 * TP-Link U-Boot decompresses the kernel with LZMA ("LZMA ERROR %d" in its strings). */
static int looks_lzma(const uint8_t *p)
{
	return p[0] == 0x5d;
}

const char *tpfw_build(const struct tpfw_build *b, uint8_t *img)
{
	if (!b->kernel_len || !looks_lzma(b->kernel))
		return "kernel must be an LZMA-alone stream (first byte 0x5d)";
	if (b->rootfs_ofs % TPFW_ERASE_BLOCK)
		return "rootfs offset must be a multiple of 0x10000 (flash erase block)";
	if (TPFW_HDR_LEN + b->kernel_len > b->rootfs_ofs)
		return "kernel does not fit below the rootfs offset";
	if (!b->rootfs_len || (uint64_t)b->rootfs_ofs + b->rootfs_len > TPFW_MAX_LEN)
		return "rootfs is empty or the image exceeds 0x3c0000 bytes";
	if (strlen(b->version) > 30)
		return "version string too long (max 30)";

	memset(img, 0xff, TPFW_MAX_LEN); /* 0xff = erased NOR flash */
	memset(img, 0, TPFW_HDR_LEN);
	put32(img + O_VERSION, TPFW_VERSION_V1);
	memcpy(img + O_VENDOR, "VAJRA", 5);
	snprintf((char *)img + O_FWVER, 36, "VAJRA %s", b->version);
	put32(img + O_HWID, TPFW_HWID);
	put32(img + O_HWREV, TPFW_HWREV);
	put32(img + O_KERNEL_LA, b->kernel_la);
	put32(img + O_KERNEL_EP, b->kernel_ep);
	put32(img + O_FW_LENGTH, TPFW_MAX_LEN);
	put32(img + O_KERNEL_OFS, TPFW_HDR_LEN);
	put32(img + O_KERNEL_LEN, (uint32_t)b->kernel_len);
	put32(img + O_ROOTFS_OFS, b->rootfs_ofs);
	put32(img + O_ROOTFS_LEN, (uint32_t)b->rootfs_len);
	/* boot_ofs/boot_len stay 0: VAJRA images never carry a bootloader. */
	memcpy(img + TPFW_HDR_LEN, b->kernel, b->kernel_len);
	memcpy(img + b->rootfs_ofs, b->rootfs, b->rootfs_len);

	uint8_t sum[16];
	tpfw_md5(img, TPFW_MAX_LEN, sum);
	memcpy(img + O_MD5SUM1, sum, 16);
	return NULL;
}

static int check(int ok, const char *what)
{
	printf("  [%s] %s\n", ok ? " OK " : "FAIL", what);
	return !ok;
}

int tpfw_verify(const uint8_t *img, size_t len)
{
	struct tpfw_hdr h;
	uint8_t sum[16];
	int bad = 0;

	if (len < TPFW_HDR_LEN)
		return check(0, "file shorter than the 512-byte header");
	tpfw_parse(img, &h);
	printf("  vendor=\"%s\" version=\"%s\"\n", h.vendor, h.fw_version);
	printf("  hw_id=0x%08x hw_rev=%u kernel_la=0x%08x kernel_ep=0x%08x fw_length=0x%x\n",
	       h.hw_id, h.hw_rev, h.kernel_la, h.kernel_ep, h.fw_length);
	printf("  kernel 0x%x+0x%x  rootfs 0x%x+0x%x  boot 0x%x+0x%x\n",
	       h.kernel_ofs, h.kernel_len, h.rootfs_ofs, h.rootfs_len, h.boot_ofs, h.boot_len);

	bad += check(h.version == TPFW_VERSION_V1, "header version 1");
	bad += check(h.hw_id == TPFW_HWID && h.hw_rev == TPFW_HWREV, "hardware id 0x07400006 rev 1 (TL-WR740N v6)");
	tpfw_md5(img, len, sum);
	bad += check(!memcmp(sum, h.md5sum1, 16), "header MD5 matches image");
	bad += check(h.boot_len == 0, "no embedded bootloader (bootloader images must never be flashed)");
	bad += check(len == h.fw_length && len <= TPFW_MAX_LEN, "file length == fw_length <= 0x3c0000");
	int k_ok = h.kernel_ofs == TPFW_HDR_LEN && h.kernel_len > 0 &&
		   (uint64_t)h.kernel_ofs + h.kernel_len <= len;
	bad += check(k_ok, "kernel directly after header and inside image");
	bad += check(k_ok && looks_lzma(img + h.kernel_ofs), "kernel is LZMA compressed");
	bad += check((uint64_t)h.kernel_ofs + h.kernel_len <= h.rootfs_ofs &&
		     (uint64_t)h.rootfs_ofs + h.rootfs_len <= len, "rootfs after kernel and inside image");
	return bad;
}
