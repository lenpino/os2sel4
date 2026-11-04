#!/usr/bin/env bash
# Integration test of the native ST image (Spec ST, R4).
#
# Usage: scripts/test-st.sh A [--tcg] | B
#   A        macOS, Homebrew QEMU (QEMU_X86) with -accel hvf; 60 s limit.
#   A --tcg  in the container, without acceleration; 120 s limit. From macOS
#            it re-runs itself there automatically.
#   B        macOS, VMware Fusion with the S1 mechanism (serial log); 60 s
#            limit.
#
# Requires the image of scripts/build.sh <config> st. Exits with code 0 if the
# markers of serial.log (COM2), the lines starting with «S3 servidor », «ST
# caso », «ST OK» or «proc: » (pids as «pid=N»), are exactly: the six servers
# ready, in each of the three rounds the cases 1 to 5 of sttest, the end of
# the stespera that stsrv kills while it waits («proc: fin pid=N motivo=2
# codigo=0»: it has no parent), case 6 and case 7 (time.alarm, Spec SM, R1),
# and «ST OK <config>»; if no line
# starts with «ST FALLA», «memoria: » (other than the budgets line, Spec S10), «objetos: », «consola: » nor
# «srvloop: »; if the time lines pass scripts/time_comprobar.py; and if the
# three «ST medida wait_for(10 ms)=<n> us» have 10000 <= n < 30000 and the
# three «ST medida wait_until(+50 ms) tras el plazo=<n> us» and the three
# «ST medida alarma tras el plazo=<n> us» have n < 20000
# (at or after the deadline and before deadline + 20 ms, Spec ST; sttest also
# fails on an early wake-up). compare-baseline.py drops these lines.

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
ST caso 1 now OK
ST caso 2 clock OK
ST caso 3 wait_for OK
ST caso 4 wait_until OK
ST caso 5 cancel OK
proc: fin pid=N motivo=2 codigo=0
ST caso 6 fin OK
ST caso 7 alarma OK"
done
ESPERADO="$ESPERADO
ST OK $CONFIG"

# Tolerances of the spec on the measured waits (the test tolerance, not the contract).
medidas_ok() {
    tr -d '\r' < "$1" | awk '
        { n = substr($0, index($0, "=") + 1) + 0 }
        /^ST medida wait_for\(10 ms\)=[0-9]+ us$/ { f++; if (n < 10000 || n >= 30000) mal = mal " wait_for=" n }
        /^ST medida wait_until\(\+50 ms\) tras el plazo=[0-9]+ us$/ { u++; if (n >= 20000) mal = mal " wait_until+" n }
        /^ST medida alarma tras el plazo=[0-9]+ us$/ { a++; if (n >= 20000) mal = mal " alarma+" n }
        END { if (f != 3 || u != 3 || a != 3 || mal != "") { print "test-st: medidas fuera de tolerancia o incompletas (" f ", " u ", " a "):" mal; exit 1 } }'
}

marcadores() {
    tr -d '\r' < "$1" | grep -aE '^(S3 servidor |ST caso |ST OK|proc: )' | sed -E 's/pid=[0-9]+/pid=N/' || true
}

completo() {
    [ "$(marcadores "$1")" = "$ESPERADO" ]
}

# Failure line that ends the test before the limit.
fallo() {
    tr -d '\r' < "$1" | sin_presupuestos | grep -aE -m1 '^(ST FALLA|memoria: |objetos: |consola: |srvloop: |S3 FALLO SERVIDOR|S3 arranque detenido|S3 FALLA)' || true
}

esperar() {
    local log=$1 timeout=$2 pid=${3:-} start=$SECONDS f
    while [ $((SECONDS - start)) -lt "$timeout" ]; do
        f=$(fallo "$log")
        if [ -n "$f" ]; then
            sleep 1
            echo "test-st: $f" >&2
            return 1
        fi
        if completo "$log"; then
            sleep 1
            f=$(fallo "$log")
            if [ -z "$f" ] && completo "$log"; then
                time_ok "$log" "$CONFIG" >&2 || return 1
                medidas_ok "$log" >&2 || return 1
                echo "test-st: «ST OK ${CONFIG}» con los seis casos en tres vueltas, en $((SECONDS - start)) s"
                tr -d '\r' < "$log" | grep -a '^ST medida ' | sort | uniq -c | sed 's/^/test-st: /' 
                return 0
            fi
        fi
        if [ -n "$pid" ] && ! kill -0 "$pid" 2>/dev/null; then
            echo "test-st: el emulador terminó sin las líneas esperadas" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-st: no aparecieron las líneas esperadas en $timeout s" >&2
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
    IMG="$ROOT/out/A-st"
    [ -f "$IMG/kernel.elf32" ] && [ -f "$IMG/roottask.elf" ] \
        || die "faltan imágenes en out/A-st; ejecute scripts/build.sh A st"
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
ISO="$ROOT/out/B-st/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-st/os2sel4.iso; ejecute scripts/build.sh B st"
VM_DIR="$ROOT/out/B-st/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-st/serial.log"
COM1_LOG="$ROOT/out/B-st/com1.log"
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
