# Imagen de build de os2sel4 (Spec S1, R1).
#
# Extiende la imagen base de seL4 (seL4-CAmkES-L4v-dockerfiles), fijada por
# digest, y añade Open Watcom v2, GRUB, xorriso, mtools, gdb-multiarch y
# qemu-system-x86 (variante TCG). Todas las versiones están en toolchain.lock.

ARG SEL4_BASE=trustworthysystems/sel4@sha256:00ee29afe8760dbc5e0dd313fa5845c2d73866e0cba565b7012eacbc5b1004f7
FROM ${SEL4_BASE}

# Paquetes de Debian. qemu-system-x86 ya viene en la base; se declara para que
# la imagen no dependa de ese detalle.
RUN apt-get update \
 && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        grub-pc-bin grub-common xorriso mtools \
        gdb-multiarch \
        qemu-system-x86 \
        python3 \
        xz-utils ca-certificates curl \
 && rm -rf /var/lib/apt/lists/*

# Python 3.11 o superior: stubgen usa tomllib (D-31).
RUN python3 -c 'import sys, tomllib; assert sys.version_info >= (3, 11), sys.version'

# Open Watcom v2: snapshot mensual, verificado por SHA-256.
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

# Marca que usan los scripts para saber que corren dentro del contenedor.
ENV OS2SEL4_CONTAINER=1

# El repositorio se monta aquí (scripts/common.sh).
WORKDIR /os2sel4
