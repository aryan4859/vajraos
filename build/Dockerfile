# Build root for OpenWrt 19.07.x (needs Python 2.7 and an era-appropriate host toolchain).
# python3 is also required: the Image Builder's per-image JSON metadata step uses it.
FROM ubuntu:18.04@sha256:152dc042452c496007f07ca9127571cb9c29697f42acbfad72324b2bb2e43c98

ENV DEBIAN_FRONTEND=noninteractive LC_ALL=C.UTF-8 LANG=C.UTF-8
RUN apt-get update && apt-get install -y --no-install-recommends \
      build-essential gawk gettext git file wget unzip xz-utils bzip2 rsync \
      python2.7 python python3 libncurses5-dev zlib1g-dev libssl-dev ca-certificates \
    && rm -rf /var/lib/apt/lists/*

RUN useradd -m -u 1000 builder
USER builder
WORKDIR /home/builder
