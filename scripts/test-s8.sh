#!/usr/bin/env bash
# Integration test of the S8 image (Spec S8, R8).
#
# Usage: scripts/test-s8.sh A [--tcg] | B
#   A        macOS, Homebrew QEMU (QEMU_X86) with -accel hvf; 60 s limit.
#   A --tcg  in the container, without acceleration; 120 s limit. From macOS
#            it re-runs itself there automatically.
#   B        macOS, VMware Fusion with the S1 mechanism (serial log); 60 s
#            limit.
#
# Requires the image of scripts/build.sh <config> s8. Exits with code 0 if
# serial.log (COM2) contains, in this order, «S3 servidor memory listo»,
# «S3 servidor objects listo», «S3 servidor console listo», «S3 servidor os2
# listo», ten «S8 nativo OK» and «S8 OK <config>», and no line starting with
# «memoria: » (other than the budgets line, Spec S10), «objetos: » nor «consola: »; and com1.log (COM1) contains ten
# «S8 nativo» lines written by io.write.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
check_config "$CONFIG"
TCG=0
case "${2:-}" in
    "") ;;
    --tcg) [ "$CONFIG" = A ] || die "--tcg solo existe en A"; TCG=1 ;;
    *) die "opción desconocida «${2}»" ;;
esac

ESPERADO=(
    "S3 servidor memory listo"
    "S3 servidor objects listo"
    "S3 servidor console listo"
    "S3 servidor os2 listo"
    "S8 OK $CONFIG"
)
SONDAS=10

# True if serial.log contains the expected lines in order, the ten «S8 nativo
# OK» before «S8 OK», no error line from the servers and, in com1.log, ten
# «S8 nativo».
completo() {
    local log=$1 previa=0 linea n ok
    for linea in "${ESPERADO[@]}"; do
        # Only the output counts (BUG-015): with pipefail, grep -m1 stopping
        # early gives tr a SIGPIPE and the pipe status 141 with the line found.
        n=$(tr -d '\r' < "$log" | grep -anxF -m1 "$linea" | cut -d: -f1 || true)
        [ -n "$n" ] && [ "$n" -gt "$previa" ] || return 1
        previa=$n
    done
    ok=$(tr -d '\r' < "$log" | head -n "$previa" | grep -acxF "S8 nativo OK" || true)
    [ "$ok" -eq "$SONDAS" ] || return 1
    ok=$(tr -d '\r' < "$COM1_LOG" | grep -acxF "S8 nativo" || true)
    [ "$ok" -eq "$SONDAS" ] || return 1
    ! tr -d '\r' < "$log" | sin_presupuestos | grep -aE '^(memoria|objetos|consola): ' >/dev/null
}

# Failure line that ends the test before the limit.
fallo() {
    tr -d '\r' < "$1" | sin_presupuestos | grep -aE -m1 '^(S8 FALLA|S8 nativo FALLA|memoria: |objetos: |consola: |S3 FALLO SERVIDOR|S3 arranque detenido)' || true
}

esperar() {
    local log=$1 timeout=$2 pid=${3:-} start=$SECONDS f
    while [ $((SECONDS - start)) -lt "$timeout" ]; do
        if completo "$log"; then
            sleep 1
            if completo "$log"; then
                time_ok "$log" "$CONFIG" >&2 || return 1
                echo "test-s8: «S8 OK ${CONFIG}» y las líneas previas en orden, en $((SECONDS - start)) s"
                return 0
            fi
        fi
        f=$(fallo "$log")
        if [ -n "$f" ]; then
            sleep 1
            echo "test-s8: $f" >&2
            return 1
        fi
        if [ -n "$pid" ] && ! kill -0 "$pid" 2>/dev/null; then
            echo "test-s8: el emulador terminó sin las líneas esperadas" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-s8: no aparecieron las líneas esperadas en $timeout s" >&2
    return 1
}

if [ "$CONFIG" = A ]; then
    TCG_CPU=(-cpu "Haswell-noTSX,-vme,+pdpe1gb,-pcid,-invpcid,-tsc-deadline,+syscall,+lm,enforce")
    if [ "$TCG" = 1 ]; then
        container_exec "$0" "$@"
        QEMU=qemu-system-x86_64
        TIMEOUT=120
        ACCEL=("${TCG_CPU[@]}")
    else
        in_container && die "la variante hvf corre en macOS; dentro del contenedor use --tcg"
        QEMU=${QEMU_X86:-$(brew --prefix qemu)/bin/qemu-system-x86_64}
        TIMEOUT=60
        ACCEL=(-accel hvf -cpu host)
    fi
    [ -x "$QEMU" ] || command -v "$QEMU" >/dev/null || die "no existe QEMU en «${QEMU}»"
    IMG="$ROOT/out/A-s8"
    [ -f "$IMG/kernel.elf32" ] && [ -f "$IMG/roottask.elf" ] \
        || die "faltan imágenes en out/A-s8; ejecute scripts/build.sh A s8"
    LOG="$IMG/serial.log"
    COM1_LOG="$IMG/com1.log"
    : > "$LOG"
    : > "$COM1_LOG"
    echo "QEMU: $QEMU ($("$QEMU" --version | head -1))"
    "$QEMU" "${ACCEL[@]}" -m 1G -nographic -no-reboot \
        -kernel "$IMG/kernel.elf32" -append "$KERNEL_CMDLINE" -initrd "$IMG/roottask.elf" \
        -serial "file:$COM1_LOG" -serial "file:$LOG" -monitor none </dev/null >/dev/null 2>&1 &
    QEMU_PID=$!
    tail -n +1 -f "$LOG" &
    TAIL_PID=$!
    trap 'kill "$QEMU_PID" "$TAIL_PID" 2>/dev/null || true; wait "$QEMU_PID" "$TAIL_PID" 2>/dev/null || true' EXIT
    esperar "$LOG" "$TIMEOUT" "$QEMU_PID"
    exit $?
fi

# B: VMware Fusion, like scripts/run-fusion.sh.
in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-s8/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-s8/os2sel4.iso; ejecute scripts/build.sh B s8"
VM_DIR="$ROOT/out/B-s8/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-s8/serial.log"
COM1_LOG="$ROOT/out/B-s8/com1.log"
if "$VMRUN" -T fusion list | grep -qF "$VMX"; then
    "$VMRUN" -T fusion stop "$VMX" hard
fi
rm -rf "$VM_DIR"
mkdir -p "$VM_DIR"
rm -f "$LOG" "$COM1_LOG"
sed -e "s|@ISO@|$ISO|" -e "s|@SERIAL_LOG@|$LOG|" -e "s|@COM1_LOG@|$COM1_LOG|" \
    "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$VMX"
echo "Fusion: $("$VMRUN" | grep -m1 'vmrun version')"
"$VMRUN" -T fusion start "$VMX" nogui
trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true' EXIT
touch "$LOG" "$COM1_LOG"
rc=0
esperar "$LOG" 60 || rc=$?
tr -d '\r' < "$LOG" | grep -av '^\s*$'
exit $rc
