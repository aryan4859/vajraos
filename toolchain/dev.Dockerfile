# Host development/test container (matches the Ubuntu 24.04 development host).
# musl-gcc builds static host binaries against musl, the libc chosen for the target.
FROM ubuntu:24.04@sha256:562111b88caa79c71391c0c4d3c2114a7d5c35915c20561fd893cb1e07929e6b

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends build-essential musl-tools \
      unzip xz-utils wget ca-certificates iptables iproute2 dnsmasq-base linux-libc-dev \
      bind9-dnsutils jq python3 \
    && rm -rf /var/lib/apt/lists/*
# musl-gcc has no kernel UAPI headers (netlink etc.); expose the system ones without glibc headers.
RUN M=/usr/include/x86_64-linux-musl && ln -s /usr/include/linux $M/linux \
    && ln -s /usr/include/x86_64-linux-gnu/asm $M/asm && ln -s /usr/include/asm-generic $M/asm-generic
