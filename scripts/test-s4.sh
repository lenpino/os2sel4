#!/usr/bin/env bash
# Integration test of the S4 image (Spec S4, R6; milestone 3).
#
# Usage: scripts/test-s4.sh B
#   B   macOS, VMware Fusion with the S1 mechanism (serial log); 60 s limit.
#       There is no VT-x in A.
#
# Requires the image of scripts/build.sh B s4. Exits with code 0 if
# serial.log (COM2) contains, in this order, «S3 servidor memory listo»,
# «S3 servidor objects listo», «S3 servidor console listo», «S3 servidor os2
# listo», «S4 caso 1 OK» to «S4 caso 17 OK» three times and «S4 OK B»; also
# exactly one «monitor: VMCALL desconocido» line, one «monitor: selector» and
# one «monitor: error interno» (case 17) per round, no line starting with
# «memoria: » (other than the budgets line, Spec S10), «objetos: » nor «consola: » (Spec S8, R8), and com1.log (COM1)
# has three «S4 hola» lines (case 10).

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba S4 solo existe en B (use: scripts/test-s4.sh B)"
VUELTAS=3
CASOS=17

ESPERADO=("S3 servidor memory listo" "S3 servidor objects listo" "S3 servidor console listo"
    "S3 servidor os2 listo")
for ((v = 0; v < VUELTAS; v++)); do
    for ((n = 1; n <= CASOS; n++)); do
        ESPERADO+=("S4 caso $n OK")
    done
done
ESPERADO+=("S4 OK B")

# True if serial.log has the expected lines in order (each one after the
# previous one), the monitor logs and no «memoria: ».
completo() {
    local log=$1 lineas previa=0 linea n
    lineas=$(tr -d '\r' < "$log")
    for linea in "${ESPERADO[@]}"; do
        # Only the output counts (BUG-015): with pipefail, grep -m1 stopping
        # early gives tail a SIGPIPE and the pipe status 141 with the line found.
        n=$(printf '%s\n' "$lineas" | tail -n +$((previa + 1)) | grep -anxF -m1 "$linea" | cut -d: -f1 || true)
        [ -n "$n" ] || return 1
        previa=$((previa + n))
    done
    [ "$(printf '%s\n' "$lineas" | grep -ac '^monitor: VMCALL desconocido ' || true)" -eq "$VUELTAS" ] || return 1
    [ "$(printf '%s\n' "$lineas" | grep -ac '^monitor: selector ' || true)" -eq "$VUELTAS" ] || return 1
    [ "$(printf '%s\n' "$lineas" | grep -ac '^monitor: error interno ' || true)" -eq "$VUELTAS" ] || return 1
    [ "$(tr -d '\r' < "$COM1_LOG" | grep -acxF "S4 hola" || true)" -eq "$VUELTAS" ] || return 1
    ! printf '%s\n' "$lineas" | sin_presupuestos | grep -aE '^(memoria|objetos|consola): ' >/dev/null
}

fallo() {
    tr -d '\r' < "$1" | sin_presupuestos | grep -aE -m1 '^(S4 FALLA|monitor: VM entry|monitor: error de seL4|memoria: |objetos: |consola: |S3 FALLO SERVIDOR|S3 arranque detenido)' || true
}

esperar() {
    local log=$1 timeout=$2 start=$SECONDS f
    while [ $((SECONDS - start)) -lt "$timeout" ]; do
        if completo "$log"; then
            sleep 1
            if completo "$log"; then
                time_ok "$log" "$CONFIG" >&2 || return 1
                echo "test-s4: «S4 OK B» y las líneas previas en orden, en $((SECONDS - start)) s"
                return 0
            fi
        fi
        f=$(fallo "$log")
        if [ -n "$f" ]; then
            sleep 2
            echo "test-s4: $f" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-s4: no aparecieron las líneas esperadas en $timeout s" >&2
    return 1
}

# B: VMware Fusion, like scripts/run-fusion.sh.
in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-s4/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-s4/os2sel4.iso; ejecute scripts/build.sh B s4"
VM_DIR="$ROOT/out/B-s4/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-s4/serial.log"
COM1_LOG="$ROOT/out/B-s4/com1.log"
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
