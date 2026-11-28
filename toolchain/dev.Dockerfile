# Host development/test container (matches the Ubuntu 24.04 development host).
# musl-gcc builds static host binaries against musl, the libc chosen for the target.
FROM ubuntu:24.04@sha256:562111b88caa79c71391c0c4d3c2114a7d5c35915c20561fd893cb1e07929e6b

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends build-essential musl-tools \
      unzip xz-utils wget ca-certificates \
    && rm -rf /var/lib/apt/lists/*
