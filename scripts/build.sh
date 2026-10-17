#!/usr/bin/env bash
# Compila seL4 y la root task para una configuración (Spec S1, R3). Antes
# ejecuta stubgen (Spec S2, R8).
# Uso: scripts/build.sh A|B [s3|s5|s7|s8] | B s4
#   sin imagen  humo de S1; código generado en out/gen/; imágenes en out/<config>/
#   s3          root task de S3 con los servidores de eco de test/s3/ (Spec S3,
#               R9); código generado en out/gen-s3/; imágenes en out/<config>-s3/
#   s7          consola real con los procesos de test/s7/ (Spec S7, R6); código
#               generado en out/gen-s7/; imágenes en out/<config>-s7/
#   s5          memoria y consola reales con la personalidad de test/s5/ (Spec
#               S5, R6); código generado en out/gen-s5/; imágenes en
#               out/<config>-s5/
#   s8          memoria, objects y consola reales con la personalidad y el
#               proceso nativo de test/s8/ (Spec S8, R8); código generado en
#               out/gen-s8/; imágenes en out/<config>-s8/
#   s4          además, el monitor VT-x con la personalidad de test/s4/ (Spec
#               S4, R6); solo B; código generado en out/gen-s4/; imágenes en
#               out/B-s4/
# Corre en el contenedor; desde macOS se reejecuta allí automáticamente.
# B incluye además os2sel4.iso.

set -euo pipefail
source "$(dirname "$0")/common.sh"
container_exec "$0" "$@"

CONFIG=${1:-}
check_config "$CONFIG"
IMAGE=${2:-s1}
case "$IMAGE" in
    s1) SUFFIX=""; GEN="$ROOT/out/gen" ;;
    s3) SUFFIX="-s3"; GEN="$ROOT/out/gen-s3" ;;
    s7) SUFFIX="-s7"; GEN="$ROOT/out/gen-s7" ;;
    s5) SUFFIX="-s5"; GEN="$ROOT/out/gen-s5" ;;
    s8) SUFFIX="-s8"; GEN="$ROOT/out/gen-s8" ;;
    s4) SUFFIX="-s4"; GEN="$ROOT/out/gen-s4"
        [ "$CONFIG" = B ] || die "la imagen s4 solo existe en B (el monitor necesita VT-x)" ;;
    *) die "imagen desconocida «${IMAGE}» (use s3, s4, s5, s7, s8 u omítala)" ;;
esac

BUILD_DIR="$ROOT/out/build-$CONFIG$SUFFIX"
OUT_DIR="$ROOT/out/$CONFIG$SUFFIX"

rm -rf "$BUILD_DIR" "$OUT_DIR"
mkdir -p "$BUILD_DIR" "$OUT_DIR"

# Código generado desde idl/ y api/ (S2, R8), antes de compilar. La imagen S3
# agrega la IDL de los servicios de eco y usa test/s3/servers.toml (S3, R9).
"$ROOT/scripts/stubgen.sh"
if [ "$IMAGE" = s3 ]; then
    python3 "$ROOT/tools/stubgen/stubgen.py" --idl "$ROOT/idl" --idl "$ROOT/test/s3/idl" --api "$ROOT/api" \
        --servers "$ROOT/test/s3/servers.toml" --out "$GEN"
elif [ "$IMAGE" = s7 ]; then
    # La imagen S7 usa los ecos de memoria y OS/2 de S3 (S7, R5).
    python3 "$ROOT/tools/stubgen/stubgen.py" --idl "$ROOT/idl" --idl "$ROOT/test/s3/idl" --api "$ROOT/api" \
        --servers "$ROOT/test/s7/servers.toml" --out "$GEN"
elif [ "$IMAGE" = s5 ]; then
    # La imagen S5 usa la IDL de producción con test/s5/servers.toml (S5, R6).
    python3 "$ROOT/tools/stubgen/stubgen.py" --idl "$ROOT/idl" --api "$ROOT/api" \
        --servers "$ROOT/test/s5/servers.toml" --out "$GEN"
elif [ "$IMAGE" = s8 ]; then
    # La imagen S8 usa la IDL de producción con test/s8/servers.toml (S8, R8).
    python3 "$ROOT/tools/stubgen/stubgen.py" --idl "$ROOT/idl" --api "$ROOT/api" \
        --servers "$ROOT/test/s8/servers.toml" --out "$GEN"
elif [ "$IMAGE" = s4 ]; then
    # La imagen S4 usa la IDL de producción con test/s4/servers.toml (S4, R6).
    python3 "$ROOT/tools/stubgen/stubgen.py" --idl "$ROOT/idl" --api "$ROOT/api" \
        --servers "$ROOT/test/s4/servers.toml" --out "$GEN"
fi

cmake -S "$ROOT" -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$ROOT/kernel/seL4/gcc.cmake" \
    -DCROSS_COMPILER_PREFIX= \
    -DOS2SEL4_IMAGE="$IMAGE" \
    -DOS2SEL4_GEN="$GEN" \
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
    cat > "$ISO_ROOT/boot/grub/grub.cfg" <<GRUB
set timeout=0
set default=0
menuentry "os2sel4 B" {
    multiboot --quirk-modules-after-kernel /boot/kernel.elf32 $KERNEL_CMDLINE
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

echo "Imágenes de $CONFIG ($IMAGE) en out/$CONFIG$SUFFIX/:"
ls -l "$OUT_DIR"
