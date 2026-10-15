#!/usr/bin/env bash
# Arranca la configuración A en QEMU y espera la línea de humo (Spec S1, R6).
#
# Uso: scripts/run-qemu.sh [--tcg] [--gdb]
#   (sin opciones)  macOS, QEMU de Homebrew con -accel hvf; límite de 20 s.
#   --tcg           en el contenedor, sin aceleración; límite de 120 s.
#                   Desde macOS se reejecuta allí automáticamente.
#   --gdb           añade -s -S (stub en el puerto 1234) y no aplica límite;
#                   se conecta con scripts/gdb-A.sh. En macOS usa TCG con el
#                   mismo QEMU_X86: con hvf, QEMU 9.2.3 no admite el stub.
#
# En macOS el QEMU se toma de QEMU_X86 (por omisión,
# $(brew --prefix qemu)/bin/qemu-system-x86_64). Nunca se usa el del PATH.
# Termina con código 0 si aparece «S1 OK A» antes del límite.
#
# Puertos serie (Spec S7, D-61): COM1 va a out/A/com1.log y COM2 (kernel y
# depuración) a out/A/serial.log; con --gdb, COM2 va a la terminal.

set -euo pipefail
source "$(dirname "$0")/common.sh"

TCG=0
GDB=0
for arg in "$@"; do
    case "$arg" in
        --tcg) TCG=1 ;;
        --gdb) GDB=1 ;;
        *) die "opción desconocida «$arg»" ;;
    esac
done

# CPU para TCG: modelo con nombre y «enforce» para que no cambie en silencio.
# Con Nehalem el kernel se detiene tras «Mapping kernel window is done»;
# Haswell-noTSX arranca. TCG no implementa PCID, INVPCID ni tsc-deadline.
TCG_CPU=(-cpu "Haswell-noTSX,-vme,+pdpe1gb,-pcid,-invpcid,-tsc-deadline,+syscall,+lm,enforce")

if [ "$TCG" = 1 ]; then
    container_exec "$0" "$@"
    QEMU=qemu-system-x86_64
    TIMEOUT=120
    ACCEL=("${TCG_CPU[@]}")
else
    in_container && die "la variante hvf corre en macOS; dentro del contenedor use --tcg"
    QEMU=${QEMU_X86:-$(brew --prefix qemu)/bin/qemu-system-x86_64}
    TIMEOUT=20
    if [ "$GDB" = 1 ]; then
        ACCEL=("${TCG_CPU[@]}")
    else
        ACCEL=(-accel hvf -cpu host)
    fi
fi
[ -x "$QEMU" ] || command -v "$QEMU" >/dev/null || die "no existe QEMU en «$QEMU»"

IMG="$ROOT/out/A"
[ -f "$IMG/kernel.elf32" ] && [ -f "$IMG/roottask.elf" ] \
    || die "faltan imágenes en out/A; ejecute scripts/build.sh A"

LOG="$IMG/serial.log"
COM1_LOG="$IMG/com1.log"
: > "$LOG"
: > "$COM1_LOG"

QEMU_ARGS=("${ACCEL[@]}" -m 512 -nographic -no-reboot
    -kernel "$IMG/kernel.elf32" -append "$KERNEL_CMDLINE" -initrd "$IMG/roottask.elf")

if [ "$GDB" = 1 ]; then
    echo "QEMU espera a gdb en el puerto 1234 (scripts/gdb-A.sh). Salir: Ctrl-A x"
    exec "$QEMU" "${QEMU_ARGS[@]}" -serial "file:$COM1_LOG" -serial mon:stdio -s -S
fi

echo "QEMU: $QEMU ($("$QEMU" --version | head -1))"
"$QEMU" "${QEMU_ARGS[@]}" -serial "file:$COM1_LOG" -serial "file:$LOG" -monitor none \
    </dev/null >/dev/null 2>&1 &
QEMU_PID=$!
tail -n +1 -f "$LOG" &
TAIL_PID=$!
cleanup() {
    kill "$QEMU_PID" "$TAIL_PID" 2>/dev/null || true
    wait "$QEMU_PID" "$TAIL_PID" 2>/dev/null || true
}
trap cleanup EXIT

START=$SECONDS
while [ $((SECONDS - START)) -lt "$TIMEOUT" ]; do
    if grep -q "^S1 OK A" "$LOG"; then
        sleep 1
        echo "run-qemu: «S1 OK A» en $((SECONDS - START)) s"
        exit 0
    fi
    kill -0 "$QEMU_PID" 2>/dev/null || { echo "run-qemu: QEMU terminó sin la línea esperada" >&2; exit 1; }
    sleep 1
done
echo "run-qemu: no apareció «S1 OK A» en $TIMEOUT s" >&2
exit 1
