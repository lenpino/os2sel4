#!/usr/bin/env bash
# Boots configuration A in QEMU and waits for the smoke line (Spec S1, R6).
#
# Usage: scripts/run-qemu.sh [--tcg] [--gdb] [--qmp SOCKET] [--imagen NAME]
#   (no options)    macOS, Homebrew QEMU with -accel hvf; 20 s limit.
#   --tcg           in the container, without acceleration; 120 s limit.
#                   From macOS it re-runs itself there automatically.
#   --gdb           adds -s -S (stub on port 1234) and applies no limit;
#                   attach with scripts/gdb-A.sh. On macOS it uses TCG with the
#                   same QEMU_X86: with hvf, QEMU 9.2.3 does not support the stub.
#   --qmp SOCKET    also opens a QMP server on the Unix socket SOCKET (Spec H8,
#                   R1; D-312), without waiting for a client. macOS only. The
#                   other arguments of QEMU do not change.
#   --imagen NAME   boots out/A-NAME instead of out/A (for example, h8) and
#                   does not wait for «S1 OK A»: it returns when QEMU ends
#                   (with QMP «quit», for example), with code 0, or kills it
#                   after 600 s, with code 1. Whoever drives the run reads
#                   the logs of out/A-NAME.
#
# On macOS QEMU is taken from QEMU_X86 (by default,
# $(brew --prefix qemu)/bin/qemu-system-x86_64). The one in PATH is never used.
# Exits with code 0 if «S1 OK A» appears before the limit.
#
# Serial ports (Spec S7, D-61): COM1 goes to out/A/com1.log and COM2 (kernel
# and debugging) to out/A/serial.log; with --gdb, COM2 goes to the terminal.

set -euo pipefail
source "$(dirname "$0")/common.sh"

TCG=0
GDB=0
QMP=""
IMAGEN=""
ARGS=("$@")
while [ $# -gt 0 ]; do
    case "$1" in
        --tcg) TCG=1 ;;
        --gdb) GDB=1 ;;
        --qmp) [ $# -ge 2 ] || die "--qmp requiere la ruta del socket"; QMP=$2; shift ;;
        --imagen)
            [ $# -ge 2 ] || die "--imagen requiere un nombre"
            [[ "$2" =~ ^[a-z0-9]+$ ]] || die "nombre de imagen inválido «$2»"
            IMAGEN=$2; shift ;;
        *) die "opción desconocida «$1»" ;;
    esac
    shift
done
set -- ${ARGS[@]+"${ARGS[@]}"}
[ -z "$QMP" ] || [ "$TCG" = 0 ] || die "--qmp no se combina con --tcg (el socket quedaría en el contenedor)"

# CPU for TCG: a named model and «enforce» so that it does not change silently.
# With Nehalem the kernel stops after «Mapping kernel window is done»;
# Haswell-noTSX boots. TCG implements neither PCID, INVPCID nor tsc-deadline.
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

IMG="$ROOT/out/A${IMAGEN:+-$IMAGEN}"
[ -f "$IMG/kernel.elf32" ] && [ -f "$IMG/roottask.elf" ] \
    || die "faltan imágenes en ${IMG#"$ROOT"/}; ejecute scripts/build.sh A $IMAGEN"

LOG="$IMG/serial.log"
COM1_LOG="$IMG/com1.log"
: > "$LOG"
: > "$COM1_LOG"

QEMU_ARGS=("${ACCEL[@]}" -m 512 -nographic -no-reboot
    -kernel "$IMG/kernel.elf32" -append "$KERNEL_CMDLINE" -initrd "$IMG/roottask.elf")
if [ -n "$QMP" ]; then
    rm -f "$QMP"
    QEMU_ARGS+=(-qmp "unix:$QMP,server=on,wait=off")
fi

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
if [ -n "$IMAGEN" ]; then
    while [ $((SECONDS - START)) -lt 600 ]; do
        if ! kill -0 "$QEMU_PID" 2>/dev/null; then
            echo "run-qemu: QEMU terminó en $((SECONDS - START)) s (imagen $IMAGEN)"
            exit 0
        fi
        sleep 1
    done
    echo "run-qemu: QEMU seguía corriendo tras 600 s (imagen $IMAGEN)" >&2
    exit 1
fi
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
