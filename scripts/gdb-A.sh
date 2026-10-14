#!/usr/bin/env bash
# Conecta gdb-multiarch al stub de QEMU de la configuración A (Spec S1, R8).
# Uso: scripts/gdb-A.sh [argumentos extra de gdb]
# Antes, en macOS: scripts/run-qemu.sh --gdb (stub en el puerto 1234).
# Corre en el contenedor; desde macOS se reejecuta allí automáticamente.
# Carga los símbolos del kernel y de la root task de out/A/.

set -euo pipefail
source "$(dirname "$0")/common.sh"
container_exec "$0" "$@"

IMG="$ROOT/out/A"
[ -f "$IMG/kernel.elf" ] && [ -f "$IMG/roottask.elf" ] \
    || die "faltan imágenes en out/A; ejecute scripts/build.sh A"

exec gdb-multiarch -q \
    -ex "set pagination off" \
    -ex "set architecture i386:x86-64" \
    -ex "file $IMG/kernel.elf" \
    -ex "add-symbol-file $IMG/roottask.elf" \
    -ex "target remote host.docker.internal:1234" \
    "$@"
