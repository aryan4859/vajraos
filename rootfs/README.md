# VAJRA root filesystem (Phase 3)

Minimal, C-first rootfs: VAJRA's own init (`vajra-init` as PID 1) supervises
services; BusyBox provides the shell and classic utilities; everything is
statically linked against musl.

```
rootfs/
├── etc/vajra/            hostname, services, config, rc.boot, rc.shutdown
│                         (the files vajra-init reads; formats in
│                         modules/vajra-core/README.md)
├── versions.sh           BusyBox 1.38.0, pinned with sha256
├── busybox.config.frag   static, no-unicode, no-LFS, over busybox defconfig
└── build.sh              assembles the staging tree (runs in the cross container)
```

`build.sh` produces, in the `vajra-cross` volume:

- **`/x/kernel/rootfs`** — the staging tree, ready as a kernel initramfs
  source (`kernel/build.sh ROOTFS_DIR=...`, the Phase 5 RAM-only boot), with
  `/init` → `/sbin/init` → `vajra-init`.
- **`/x/kernel/rootfs.squashfs`** — the flash payload, big-endian, root-owned,
  gzip — what `vajra-fw build -r` wraps into the firmware image.

Device nodes for `/dev/console` and `/dev/null` are staged for the initramfs
boot; once `vajra-init` mounts devtmpfs the kernel provides the rest.

Nothing lands in the repo: build state lives in the Docker volume.

## Phase 3 exit (docs/DEVELOPMENT.md)

Boots to a shell under QEMU malta (big-endian) — **met**: `tests/kernel/test-boot.sh`
is 7/7 (kernel banner, vajra-init as PID 1, hostname from config, rc.boot,
console shell service, BusyBox prompt, 90 s soak).
