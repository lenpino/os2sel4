#!/usr/bin/env bash
# Compila seL4 y la root task para una configuración (Spec S1, R3). Antes
# ejecuta stubgen (Spec S2, R8).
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

# Código generado desde idl/ y api/ (S2, R8), antes de compilar.
"$ROOT/scripts/stubgen.sh"

cmake -S "$ROOT" -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$ROOT/kernel/seL4/gcc.cmake" \
    -DCROSS_COMPILER_PREFIX= \
    -C "$ROOT/configs/$CONFIG.cmake"
ninja -C "$BUILD_DIR"

# Imágenes multiboot (kernel ELF32 y root task) y ELF con símbolos para gdb.
cp "$BUILD_DIR/images/kernel-x86_64-pc99" "$OUT_DIR/kernel.elf32"
cp "$BUILD_DIR/images/roottask-image-x86_64-pc99" "$OUT_DIR/roottask.elf"
cp "$BUILD_DIR/kernel/kernel.elf" "$OUT_DIR/kernel.elf"

# B arranca en Fusion con firmware BIOS: ISO con GRUB que carga las mismas
# imágenes por multiboot. El kernel ELF32 de B deja un hueco entre .boot.bss y
# .text; sin --quirk-modules-after-kernel GRUB pone ahí la root task y seL4
# falla con «mods_end_paddr > boot_state.ki_p_reg.end». SOURCE_DATE_EPOCH fija
# las fechas del ISO en la del último commit, para que dos builds del mismo
# commit den el mismo archivo.
if [ "$CONFIG" = B ]; then
    ISO_ROOT="$BUILD_DIR/iso"
    mkdir -p "$ISO_ROOT/boot/grub"
    cp "$OUT_DIR/kernel.elf32" "$OUT_DIR/roottask.elf" "$ISO_ROOT/boot/"
    cat > "$ISO_ROOT/boot/grub/grub.cfg" <<'GRUB'
set timeout=0
set default=0
menuentry "os2sel4 B" {
    multiboot --quirk-modules-after-kernel /boot/kernel.elf32
    module /boot/roottask.elf
}
GRUB
    SOURCE_DATE_EPOCH=$(git -c safe.directory="$ROOT" -C "$ROOT" log -1 --format=%ct)
    export SOURCE_DATE_EPOCH
    # Por sí solo, SOURCE_DATE_EPOCH no fija las fechas que xorriso recibe de
    # grub-mkrescue: se pasan explícitas las de los archivos, las del volumen
    # y el UUID (que se deriva de una fecha).
    ISO_UUID=$(date -u -d "@$SOURCE_DATE_EPOCH" +%Y%m%d%H%M%S00)
    grub-mkrescue -d /usr/lib/grub/i386-pc -o "$OUT_DIR/os2sel4.iso" "$ISO_ROOT" -- \
        -volume_date all_file_dates "=$SOURCE_DATE_EPOCH" \
        -volume_date c "=$SOURCE_DATE_EPOCH" \
        -volume_date m "=$SOURCE_DATE_EPOCH" \
        -volume_date uuid "$ISO_UUID" 2>&1 \
        | grep -v '^xorriso : UPDATE' || true
    [ -f "$OUT_DIR/os2sel4.iso" ] || die "grub-mkrescue no produjo out/B/os2sel4.iso"
fi

echo "Imágenes de $CONFIG en out/$CONFIG/:"
ls -l "$OUT_DIR"
