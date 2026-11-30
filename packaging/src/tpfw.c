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

static uint64_t get64le(const uint8_t *p)
{
	return (uint64_t)p[0] | (uint64_t)p[1] << 8 | (uint64_t)p[2] << 16 |
	       (uint64_t)p[3] << 24 | (uint64_t)p[4] << 32 | (uint64_t)p[5] << 40 |
	       (uint64_t)p[6] << 48 | (uint64_t)p[7] << 56;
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

uint64_t tpfw_lzma_size(const uint8_t *lzma)
{
	uint64_t sz = get64le(lzma + 5);

	return sz == UINT64_MAX ? 0 : sz; /* 0 = unknown-size marker */
}

/* Validations shared by both image kinds. Returns a reason string or NULL. */
static const char *check_kernel(const struct tpfw_build *b)
{
	if (b->kernel_len < 13 || !looks_lzma(b->kernel))
		return "kernel must be an LZMA-alone stream (first byte 0x5d)";
	/* Stock U-Boot's LZMA decoder takes its output bound from this field;
	 * TP-Link's own images carry the real size, xz's output does not. */
	if (!tpfw_lzma_size(b->kernel))
		return "kernel LZMA stream has the unknown-size marker (run scripts/fix-lzma-size.py)";
	if (strlen(b->version) > 30)
		return "version string too long (max 30)";
	return NULL;
}

/* Common TP-Link header fields; kind-specific fields come from the callers. */
static void fill_hdr(const struct tpfw_build *b, uint8_t *img)
{
	memset(img, 0, TPFW_HDR_LEN);
	put32(img + O_VERSION, TPFW_VERSION_V1);
	memcpy(img + O_VENDOR, "VAJRA", 5);
	snprintf((char *)img + O_FWVER, 36, "VAJRA %s", b->version);
	put32(img + O_HWID, TPFW_HWID);
	put32(img + O_HWREV, TPFW_HWREV);
	put32(img + O_KERNEL_LA, b->kernel_la);
	put32(img + O_KERNEL_EP, b->kernel_ep);
	put32(img + O_KERNEL_OFS, TPFW_HDR_LEN);
	put32(img + O_KERNEL_LEN, (uint32_t)b->kernel_len);
	/* boot_ofs/boot_len stay 0: VAJRA images never carry a bootloader. */
}

const char *tpfw_build(const struct tpfw_build *b, uint8_t *img)
{
	if (TPFW_HDR_LEN + b->kernel_len > TPFW_MAX_LEN)
		return "kernel plus header exceeds 0x3c0000 bytes";
	if (b->rootfs_ofs % TPFW_ERASE_BLOCK)
		return "rootfs offset must be a multiple of 0x10000 (flash erase block)";
	if (TPFW_HDR_LEN + b->kernel_len > b->rootfs_ofs)
		return "kernel does not fit below the rootfs offset";
	if (!b->rootfs_len || (uint64_t)b->rootfs_ofs + b->rootfs_len > TPFW_MAX_LEN)
		return "rootfs is empty or the image exceeds 0x3c0000 bytes";
	const char *err = check_kernel(b);
	if (err)
		return err;

	memset(img, 0xff, TPFW_MAX_LEN); /* 0xff = erased NOR flash */
	fill_hdr(b, img);
	put32(img + O_FW_LENGTH, TPFW_MAX_LEN);
	put32(img + O_ROOTFS_OFS, b->rootfs_ofs);
	put32(img + O_ROOTFS_LEN, (uint32_t)b->rootfs_len);
	memcpy(img + TPFW_HDR_LEN, b->kernel, b->kernel_len);
	memcpy(img + b->rootfs_ofs, b->rootfs, b->rootfs_len);

	uint8_t sum[16];
	tpfw_md5(img, TPFW_MAX_LEN, sum);
	memcpy(img + O_MD5SUM1, sum, 16);
	return NULL;
}

const char *tpfw_build_ramboot(const struct tpfw_build *b, uint8_t *img, size_t *out_len)
{
	if (TPFW_HDR_LEN + b->kernel_len > TPFW_MAX_LEN)
		return "kernel plus header exceeds 0x3c0000 bytes";
	const char *err = check_kernel(b);
	if (err)
		return err;
	uint64_t usz = tpfw_lzma_size(b->kernel);
	*out_len = TPFW_HDR_LEN + b->kernel_len;
	/* The decompressed kernel grows up from kernel_la while U-Boot reads the
	 * compressed stream from TPFW_RAM_LA; it must never reach it. */
	if ((uint64_t)b->kernel_la + usz > TPFW_RAM_LA)
		return "decompressed kernel would overlap the image at 0x80800000";
	if (TPFW_RAM_LA + *out_len > TPFW_RAM_TOP)
		return "image plus kernel do not fit in 32 MB DRAM";

	/* No padding: the file ends exactly after the kernel, fw_length says so. */
	fill_hdr(b, img);
	put32(img + O_FW_LENGTH, (uint32_t)*out_len);
	/* rootfs_ofs/rootfs_len stay 0: RAM-boot images carry no rootfs. */
	memcpy(img + TPFW_HDR_LEN, b->kernel, b->kernel_len);

	uint8_t sum[16];
	tpfw_md5(img, *out_len, sum);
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
	int ramboot = h.rootfs_len == 0; /* a flash image always has a rootfs */
	printf("  vendor=\"%s\" version=\"%s\"\n", h.vendor, h.fw_version);
	printf("  hw_id=0x%08x hw_rev=%u kernel_la=0x%08x kernel_ep=0x%08x fw_length=0x%x\n",
	       h.hw_id, h.hw_rev, h.kernel_la, h.kernel_ep, h.fw_length);
	printf("  kernel 0x%x+0x%x  rootfs 0x%x+0x%x  boot 0x%x+0x%x\n",
	       h.kernel_ofs, h.kernel_len, h.rootfs_ofs, h.rootfs_len, h.boot_ofs, h.boot_len);
	printf("  kind: %s image\n", ramboot ? "RAM-boot (kernel only, serial first boot)"
	                                     : "flash (kernel + rootfs, padded)");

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
	uint64_t usz = k_ok ? tpfw_lzma_size(img + h.kernel_ofs) : 0;
	if (usz)
		printf("  LZMA uncompressed size: 0x%llx bytes\n", (unsigned long long)usz);
	bad += check(k_ok && usz != 0, "LZMA header carries the uncompressed size (stock U-Boot needs it)");
	bad += check(k_ok && usz != 0 && h.kernel_ep >= h.kernel_la &&
		     (uint64_t)(h.kernel_ep - h.kernel_la) < usz, "entry point inside the decompressed kernel");
	if (ramboot)
		bad += check(h.rootfs_ofs == 0 && (uint64_t)h.kernel_ofs + h.kernel_len == len,
			     "RAM-boot image: no rootfs, file ends after the kernel");
	else
		bad += check((uint64_t)h.kernel_ofs + h.kernel_len <= h.rootfs_ofs &&
			     (uint64_t)h.rootfs_ofs + h.rootfs_len <= len, "rootfs after kernel and inside image");
	return bad;
}
