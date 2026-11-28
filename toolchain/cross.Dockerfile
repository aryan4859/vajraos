# Phase 2 toolchain build container. Same pinned Ubuntu 24.04 digest as dev.Dockerfile.
# Adds binutils/GCC build prerequisites (gmp, mpfr, mpc from Ubuntu, so GCC's own
# prerequisite download is not needed) and qemu-user, whose qemu-mips -cpu 24Kc
# is the Phase 2 exit test (docs/DEVELOPMENT.md).
FROM ubuntu:24.04@sha256:562111b88caa79c71391c0c4d3c2114a7d5c35915c20561fd893cb1e07929e6b

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
      build-essential wget ca-certificates xz-utils \
      bison flex gawk m4 texinfo file rsync bc \
      libgmp-dev libmpfr-dev libmpc-dev libisl-dev zlib1g-dev libzstd-dev \
      squashfs-tools qemu-user qemu-system-mips \
    && rm -rf /var/lib/apt/lists/*
