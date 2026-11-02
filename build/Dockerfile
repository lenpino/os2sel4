# os2sel4 build image (Spec S1, R1).
#
# Extends the seL4 base image (seL4-CAmkES-L4v-dockerfiles), pinned by digest,
# and adds Open Watcom v2, GRUB, xorriso, mtools, gdb-multiarch and
# qemu-system-x86 (TCG variant), and cppcheck (Spec SQ, R2; D-231, D-238).
# Every version is in toolchain.lock.

ARG SEL4_BASE=trustworthysystems/sel4@sha256:00ee29afe8760dbc5e0dd313fa5845c2d73866e0cba565b7012eacbc5b1004f7
FROM ${SEL4_BASE}

# Debian packages. qemu-system-x86 already comes with the base; it is declared
# so that the image does not depend on that detail.
RUN apt-get update \
 && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        grub-pc-bin grub-common xorriso mtools \
        gdb-multiarch \
        qemu-system-x86 \
        python3 \
        cppcheck=2.17.1-2 \
        xz-utils ca-certificates curl \
 && rm -rf /var/lib/apt/lists/*

# Python 3.11 or later: stubgen uses tomllib (D-31).
RUN python3 -c 'import sys, tomllib; assert sys.version_info >= (3, 11), sys.version'

# Open Watcom v2: monthly snapshot, verified by SHA-256.
ARG OW_TAG=2026-10-01-Build
ARG OW_SHA256=e6aa1b1e40ac8bbf97658d2c70fff8a4242d6ca4a1c60806f2baa5317083d4fe
RUN mkdir -p /opt/watcom \
 && curl -fsSL -o /tmp/ow.tar.xz \
        "https://github.com/open-watcom/open-watcom-v2/releases/download/${OW_TAG}/ow-snapshot.tar.xz" \
 && echo "${OW_SHA256}  /tmp/ow.tar.xz" | sha256sum -c - \
 && tar -xJf /tmp/ow.tar.xz -C /opt/watcom \
 && rm /tmp/ow.tar.xz

ENV WATCOM=/opt/watcom
ENV INCLUDE=/opt/watcom/h:/opt/watcom/h/os2
ENV EDPATH=/opt/watcom/eddat
ENV PATH=/opt/watcom/binl64:/opt/watcom/binl:${PATH}

# Marker the scripts use to know they run inside the container.
ENV OS2SEL4_CONTAINER=1

# The repository is mounted here (scripts/common.sh).
WORKDIR /os2sel4
