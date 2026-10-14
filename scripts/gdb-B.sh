#!/usr/bin/env bash
# Conecta gdb-multiarch al stub de VMware Fusion de la configuración B
# (Spec S1, R8).
# Uso: scripts/gdb-B.sh [argumentos extra de gdb]
# Antes, en macOS: scripts/run-fusion.sh --gdb (stub guest64 en el puerto 8864).
# Corre en el contenedor; desde macOS se reejecuta allí automáticamente.
# El stub de Fusion depura seL4 y la root task, no el código invitado; para el
# invitado se usarán los registros del monitor (D-21).

set -euo pipefail
source "$(dirname "$0")/common.sh"
container_exec "$0" "$@"

IMG="$ROOT/out/B"
[ -f "$IMG/kernel.elf" ] && [ -f "$IMG/roottask.elf" ] \
    || die "faltan imágenes en out/B; ejecute scripts/build.sh B"

exec gdb-multiarch -q \
    -ex "set pagination off" \
    -ex "set architecture i386:x86-64" \
    -ex "file $IMG/kernel.elf" \
    -ex "add-symbol-file $IMG/roottask.elf" \
    -ex "target remote host.docker.internal:8864" \
    "$@"
