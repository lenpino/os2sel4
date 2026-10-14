#!/usr/bin/env bash
# Compila seL4 y la root task para una configuración (Spec S1, R3).
# Uso: scripts/build.sh A|B
# Corre en el contenedor; desde macOS se reejecuta allí automáticamente.
# Deja las imágenes en out/<config>/ (B incluye además os2sel4.iso).

set -euo pipefail
source "$(dirname "$0")/common.sh"
container_exec "$0" "$@"

CONFIG=${1:-}
check_config "$CONFIG"

BUILD_DIR="$ROOT/out/build-$CONFIG"
OUT_DIR="$ROOT/out/$CONFIG"

rm -rf "$BUILD_DIR" "$OUT_DIR"
mkdir -p "$BUILD_DIR" "$OUT_DIR"

cmake -S "$ROOT" -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$ROOT/kernel/seL4/gcc.cmake" \
    -DCROSS_COMPILER_PREFIX= \
    -C "$ROOT/configs/$CONFIG.cmake"
ninja -C "$BUILD_DIR"

# Imágenes multiboot (kernel ELF32 y root task) y ELF con símbolos para gdb.
cp "$BUILD_DIR/images/kernel-x86_64-pc99" "$OUT_DIR/kernel.elf32"
cp "$BUILD_DIR/images/roottask-image-x86_64-pc99" "$OUT_DIR/roottask.elf"
cp "$BUILD_DIR/kernel/kernel.elf" "$OUT_DIR/kernel.elf"

echo "Imágenes de $CONFIG en out/$CONFIG/:"
ls -l "$OUT_DIR"
