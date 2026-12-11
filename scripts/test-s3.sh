#!/usr/bin/env bash
# Integration test of the S3 image (Spec S3, R9).
#
# Usage: scripts/test-s3.sh A [--tcg] | B
#   A        macOS, Homebrew QEMU (QEMU_X86) with -accel hvf; 60 s limit.
#   A --tcg  in the container, without acceleration; 120 s limit. From macOS
#            it re-runs itself there automatically.
#   B        macOS, VMware Fusion with the S1 mechanism (serial log); 120 s
#            limit.
#
# Requires the image of scripts/build.sh <config> s3. Exits with code 0 if
# serial.log (COM2) contains, in this order: «S3 servidor memory listo»,
# «S3 servidor objects listo» (since Spec S8),
# «S3 permiso OK», «S3 servidor console listo», «S3 servidor os2 listo» and
# «S3 OK <config>», and com1.log (COM1) contains «S3 COM1 OK» (Spec S7, R7).
# Since Spec S9 (R4b) the processes end through proc, whose proclife.exit
# reaches the memory echo: the PIDs of the «S3 eco memoria: proclife.exit
# pid=N» lines must be, in order, those of the «S3 fallo pid=N» lines (one
# per process ended).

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
    "S3 permiso OK"
    "S3 servidor console listo"
    "S3 servidor os2 listo"
    "S3 OK $CONFIG"
)

# True if serial.log contains the expected lines in order and com1.log
# contains «S3 COM1 OK». In com1.log it is searched as a substring: in A,
# SeaBIOS leaves «Booting from ROM..» in COM1 without a newline.
en_orden() {
    local log=$1 com1=$2 previa=0 linea n
    for linea in "${ESPERADO[@]}"; do
        # Only the output counts (BUG-015): with pipefail, grep -m1 stopping
        # early gives tr a SIGPIPE and the pipe status 141 with the line found.
        n=$(tr -d '\r' < "$log" | grep -anxF -m1 "$linea" | cut -d: -f1 || true)
        [ -n "$n" ] && [ "$n" -gt "$previa" ] || return 1
        previa=$n
    done
    grep -aqF "S3 COM1 OK" "$com1"
}

# PIDs of the faults and of the proclife.exit of the memory echo, in order (Spec S9).
pids() {
    tr -d '\r' < "$1" | sed -n "s/^$2\([0-9]*\)$3/\1/p" | tr '\n' ' '
}

terminaciones() {
    local log=$1 fallos exits
    fallos=$(pids "$log" 'S3 fallo pid=' ' .*')
    exits=$(pids "$log" 'S3 eco memoria: proclife.exit pid=' '')
    if [ -z "$fallos" ] || [ "$fallos" != "$exits" ]; then
        echo "test-s3: proclife.exit no corresponde a los procesos terminados" >&2
        echo "  fallos:        ${fallos:-(ninguno)}" >&2
        echo "  proclife.exit: ${exits:-(ninguno)}" >&2
        return 1
    fi
    echo "test-s3: $(echo $fallos | wc -w | tr -d ' ') procesos terminados, cada uno con su proclife.exit"
}

# Failure line that ends the test before the limit.
fallo() {
    tr -d '\r' < "$1" | grep -aE -m1 '^S3 (FALLA|FALLO SERVIDOR|arranque detenido)' || true
}

esperar() {
    local log=$1 com1=$2 timeout=$3 pid=${4:-} start=$SECONDS f
    while [ $((SECONDS - start)) -lt "$timeout" ]; do
        if en_orden "$log" "$com1"; then
            sleep 1
            time_ok "$log" "$CONFIG" >&2 || return 1
            echo "test-s3: «S3 OK ${CONFIG}» y las líneas previas en orden, en $((SECONDS - start)) s"
            terminaciones "$log"
            return
        fi
        f=$(fallo "$log")
        if [ -n "$f" ]; then
            sleep 1
            echo "test-s3: $f" >&2
            return 1
        fi
        if [ -n "$pid" ] && ! kill -0 "$pid" 2>/dev/null; then
            echo "test-s3: el emulador terminó sin las líneas esperadas" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-s3: no aparecieron las líneas esperadas en $timeout s" >&2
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
    IMG="$ROOT/out/A-s3"
    [ -f "$IMG/kernel.elf32" ] && [ -f "$IMG/roottask.elf" ] \
        || die "faltan imágenes en out/A-s3; ejecute scripts/build.sh A s3"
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
    esperar "$LOG" "$COM1_LOG" "$TIMEOUT" "$QEMU_PID"
    exit $?
fi

# B: VMware Fusion, like scripts/run-fusion.sh.
in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-s3/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-s3/os2sel4.iso; ejecute scripts/build.sh B s3"
VM_DIR="$ROOT/out/B-s3/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-s3/serial.log"
COM1_LOG="$ROOT/out/B-s3/com1.log"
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
esperar "$LOG" "$COM1_LOG" 120 || rc=$?
tr -d '\r' < "$LOG" | grep -av '^\s*$'
echo "--- com1.log"
tr -d '\r' < "$COM1_LOG" | grep -av '^\s*$'
exit $rc
