/*
 * vajra-fw — build and verify TL-WR740N v6 firmware images.
 *
 *   vajra-fw build   -k kernel.lzma -r rootfs.sqfs -R rootfs_ofs -E entry [-L load] [-V version] -o out.bin
 *   vajra-fw ramboot -k kernel-initramfs.lzma -E entry [-L load] [-V version] -o out.bin
 *   vajra-fw verify image.bin
 *
 * build   makes the flash image (kernel + rootfs, padded to 0x3c0000).
 * ramboot makes the serial first-boot image (kernel only; stock U-Boot boots
 *         it from RAM: tftpboot 0x80800000 + bootm — docs/BOOT_PROCESS.md §4).
 * verify  accepts both kinds and says which.
 * Both builders verify their own output before writing it.
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "tpfw.h"

#define MAX_INPUT (8u << 20)

static uint8_t *read_file(const char *path, size_t *len)
{
	FILE *f = fopen(path, "rb");
	uint8_t *buf = malloc(MAX_INPUT + 1);

	if (!f || !buf) {
		fprintf(stderr, "vajra-fw: %s: %s\n", path, strerror(errno));
		exit(2);
	}
	*len = fread(buf, 1, MAX_INPUT + 1, f);
	if (ferror(f) || *len > MAX_INPUT) {
		fprintf(stderr, "vajra-fw: %s: read error or larger than 8 MiB\n", path);
		exit(2);
	}
	fclose(f);
	return buf;
}

static uint32_t parse_u32(const char *s, const char *what)
{
	char *end;
	errno = 0;
	unsigned long v = strtoul(s, &end, 0);
	if (errno || *end || v > 0xffffffffUL) {
		fprintf(stderr, "vajra-fw: invalid %s '%s'\n", what, s);
		exit(2);
	}
	return (uint32_t)v;
}

static int usage(void)
{
	fprintf(stderr,
		"usage: vajra-fw build -k KERNEL.lzma -r ROOTFS -R ROOTFS_OFS -E ENTRY [-L LOAD] [-V VERSION] -o OUT\n"
		"       vajra-fw ramboot -k KERNEL.lzma -E ENTRY [-L LOAD] [-V VERSION] -o OUT\n"
		"       vajra-fw verify IMAGE\n");
	return 2;
}

static int cmd_verify(const char *path)
{
	size_t len;
	uint8_t *img = read_file(path, &len);

	printf("%s:\n", path);
	int bad = tpfw_verify(img, len);
	printf("%s\n", bad ? "RESULT: NOT FLASHABLE" : "RESULT: valid TL-WR740N v6 image (format only; does not prove it boots)");
	free(img);
	return bad ? 1 : 0;
}

static int cmd_build(int argc, char **argv)
{
	struct tpfw_build b = { .kernel_la = TPFW_KERNEL_LA, .version = "dev" };
	const char *kpath = NULL, *rpath = NULL, *out = NULL;
	int have_ofs = 0, have_ep = 0, c;

	while ((c = getopt(argc, argv, "k:r:R:E:L:V:o:")) != -1) {
		switch (c) {
		case 'k': kpath = optarg; break;
		case 'r': rpath = optarg; break;
		case 'R': b.rootfs_ofs = parse_u32(optarg, "rootfs offset"); have_ofs = 1; break;
		case 'E': b.kernel_ep = parse_u32(optarg, "entry point"); have_ep = 1; break;
		case 'L': b.kernel_la = parse_u32(optarg, "load address"); break;
		case 'V': b.version = optarg; break;
		case 'o': out = optarg; break;
		default: return usage();
		}
	}
	if (!kpath || !rpath || !out || !have_ofs || !have_ep)
		return usage();

	b.kernel = read_file(kpath, &b.kernel_len);
	b.rootfs = read_file(rpath, &b.rootfs_len);
	uint8_t *img = malloc(TPFW_MAX_LEN);
	if (!img)
		return 2;
	const char *err = tpfw_build(&b, img);
	if (err) {
		fprintf(stderr, "vajra-fw: %s\n", err);
		return 1;
	}
	printf("self-check:\n");
	if (tpfw_verify(img, TPFW_MAX_LEN)) {
		fprintf(stderr, "vajra-fw: built image failed verification, not written\n");
		return 1;
	}
	FILE *f = fopen(out, "wb");
	if (!f || fwrite(img, 1, TPFW_MAX_LEN, f) != TPFW_MAX_LEN || fclose(f)) {
		fprintf(stderr, "vajra-fw: %s: %s\n", out, strerror(errno));
		remove(out);
		return 2;
	}
	printf("wrote %s (%u bytes; kernel %zu, rootfs %zu at 0x%x, free 0x%zx)\n", out, TPFW_MAX_LEN,
	       b.kernel_len, b.rootfs_len, b.rootfs_ofs, TPFW_MAX_LEN - b.rootfs_ofs - b.rootfs_len);
	return 0;
}

static int cmd_ramboot(int argc, char **argv)
{
	struct tpfw_build b = { .kernel_la = TPFW_KERNEL_LA, .version = "dev" };
	const char *kpath = NULL, *out = NULL;
	int have_ep = 0, c;

	while ((c = getopt(argc, argv, "k:E:L:V:o:")) != -1) {
		switch (c) {
		case 'k': kpath = optarg; break;
		case 'E': b.kernel_ep = parse_u32(optarg, "entry point"); have_ep = 1; break;
		case 'L': b.kernel_la = parse_u32(optarg, "load address"); break;
		case 'V': b.version = optarg; break;
		case 'o': out = optarg; break;
		default: return usage();
		}
	}
	if (!kpath || !out || !have_ep)
		return usage();

	b.kernel = read_file(kpath, &b.kernel_len);
	uint8_t *img = malloc(TPFW_MAX_LEN);
	if (!img)
		return 2;
	size_t len;
	const char *err = tpfw_build_ramboot(&b, img, &len);
	if (err) {
		fprintf(stderr, "vajra-fw: %s\n", err);
		return 1;
	}
	printf("self-check:\n");
	if (tpfw_verify(img, len)) {
		fprintf(stderr, "vajra-fw: built image failed verification, not written\n");
		return 1;
	}
	FILE *f = fopen(out, "wb");
	if (!f || fwrite(img, 1, len, f) != len || fclose(f)) {
		fprintf(stderr, "vajra-fw: %s: %s\n", out, strerror(errno));
		remove(out);
		return 2;
	}
	printf("wrote %s (%zu bytes; kernel %zu, entry 0x%x)\n", out, len, b.kernel_len, b.kernel_ep);
	uint64_t usz = tpfw_lzma_size(b.kernel);
	printf("RAM boot at 0x%x: image 0x%x..0x%x, decompressed kernel 0x%x..0x%llx — no overlap\n",
	       TPFW_RAM_LA, TPFW_RAM_LA, (uint32_t)(TPFW_RAM_LA + len),
	       b.kernel_la, (unsigned long long)(b.kernel_la + usz));
	return 0;
}

int main(int argc, char **argv)
{
	if (argc >= 2 && !strcmp(argv[1], "build"))
		return cmd_build(argc - 1, argv + 1);
	if (argc >= 2 && !strcmp(argv[1], "ramboot"))
		return cmd_ramboot(argc - 1, argv + 1);
	if (argc == 3 && !strcmp(argv[1], "verify"))
		return cmd_verify(argv[2]);
	return usage();
}
