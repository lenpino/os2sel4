#!/usr/bin/env bash
# Integration test of the native S9 image (Spec S9, R5).
#
# Usage: scripts/test-s9.sh A [--tcg] | B
#   A        macOS, Homebrew QEMU (QEMU_X86) with -accel hvf; 60 s limit.
#   A --tcg  in the container, without acceleration; 120 s limit. From macOS
#            it re-runs itself there automatically.
#   B        macOS, VMware Fusion with the S1 mechanism (serial log); 60 s
#            limit.
#
# Requires the image of scripts/build.sh <config> s9. Exits with code 0 if the
# markers of serial.log (COM2), the lines starting with «S3 servidor », «S9
# caso » or «S9 OK», are exactly: the six servers ready (time since Spec ST,
# memory, objects, proc, console and os2), the four cases of s9test (exit, falla, inmediato
# and cancel) in each of the three rounds, and «S9 OK <config>»; and no line
# starts with «S9 FALLA», «memoria: » (other than the budgets line, Spec S10), «objetos: », «consola: », «proc: »
# (a failing cleanup step or a result without a parent: every child here has
# its parent) nor «srvloop: ».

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

ESPERADO="S3 servidor time listo
S3 servidor memory listo
S3 servidor objects listo
S3 servidor proc listo
S3 servidor console listo
S3 servidor os2 listo"
for v in 1 2 3; do
    ESPERADO="$ESPERADO
S9 caso 1 exit OK
S9 caso 2 falla OK
S9 caso 3 inmediato OK
S9 caso 4 cancel OK"
done
ESPERADO="$ESPERADO
S9 OK $CONFIG"

marcadores() {
    tr -d '\r' < "$1" | grep -aE '^(S3 servidor |S9 caso |S9 OK)' || true
}

completo() {
    [ "$(marcadores "$1")" = "$ESPERADO" ]
}

# Failure line that ends the test before the limit.
fallo() {
    tr -d '\r' < "$1" | sin_presupuestos | grep -aE -m1 '^(S9 FALLA|memoria: |objetos: |consola: |proc: |srvloop: |S3 FALLO SERVIDOR|S3 arranque detenido|S3 FALLA)' || true
}

esperar() {
    local log=$1 timeout=$2 pid=${3:-} start=$SECONDS f
    while [ $((SECONDS - start)) -lt "$timeout" ]; do
        f=$(fallo "$log")
        if [ -n "$f" ]; then
            sleep 1
            echo "test-s9: $f" >&2
            return 1
        fi
        if completo "$log"; then
            sleep 1
            f=$(fallo "$log")
            if [ -z "$f" ] && completo "$log"; then
                time_ok "$log" "$CONFIG" >&2 || return 1
                echo "test-s9: «S9 OK ${CONFIG}» con los cuatro casos en tres vueltas, en $((SECONDS - start)) s"
                return 0
            fi
        fi
        if [ -n "$pid" ] && ! kill -0 "$pid" 2>/dev/null; then
            echo "test-s9: el emulador terminó sin las líneas esperadas" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-s9: no aparecieron las líneas esperadas en $timeout s" >&2
    echo "--- marcadores:" >&2
    marcadores "$log" >&2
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
    IMG="$ROOT/out/A-s9"
    [ -f "$IMG/kernel.elf32" ] && [ -f "$IMG/roottask.elf" ] \
        || die "faltan imágenes en out/A-s9; ejecute scripts/build.sh A s9"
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
ISO="$ROOT/out/B-s9/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-s9/os2sel4.iso; ejecute scripts/build.sh B s9"
VM_DIR="$ROOT/out/B-s9/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-s9/serial.log"
COM1_LOG="$ROOT/out/B-s9/com1.log"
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
