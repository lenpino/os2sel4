#!/usr/bin/env bash
# Integration test of the S11 image (Spec S11; D-224; B only): the sink server
# and the measurement guest SINKMED.EXE (test/s11/README.md).
#
# Usage: scripts/test-s11.sh B
#   B   macOS, VMware Fusion with the S1 mechanism (serial logs); 300 s limit.
#       There is no VT-x in A.
#
# Requires the image of scripts/build.sh B s11. Exits with code 0 when
# scripts/s11_comprobar.py accepts COM2 (serial.log) and COM1 (com1.log). At
# the end it prints the summary of scripts/s11_medidas.py, with no threshold.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba S11 solo existe en B (use: scripts/test-s11.sh B)"

in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-s11/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-s11/os2sel4.iso; ejecute scripts/build.sh B s11"
VM_DIR="$ROOT/out/B-s11/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-s11/serial.log"
COM1_LOG="$ROOT/out/B-s11/com1.log"

comprobar() {
    python3 "$ROOT/scripts/s11_comprobar.py" "$LOG" "$COM1_LOG"
}

esperar() {
    local timeout=$1 start=$SECONDS salida rc
    while [ $((SECONDS - start)) -lt "$timeout" ]; do
        rc=0
        salida=$(comprobar) || rc=$?
        if [ "$rc" -eq 0 ]; then
            sleep 1
            rc=0
            salida=$(comprobar) || rc=$?
            if [ "$rc" -eq 0 ]; then
                time_ok "$LOG" "$CONFIG" >&2 || return 1
                echo "test-s11: $salida, en $((SECONDS - start)) s"
                return 0
            fi
        fi
        if [ "$rc" -eq 2 ]; then
            conservar_intento "$salida" "$LOG" "$COM1_LOG" | sed "s/^/test-s11: /" >&2
            sleep 2
            echo "test-s11: $(comprobar || true)" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-s11: no aparecieron las líneas esperadas en $timeout s: $salida" >&2
    return 1
}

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
esperar 300 || rc=$?
python3 "$ROOT/scripts/s11_medidas.py" "$LOG" "$COM1_LOG" || true
echo "== COM2 (serial.log)"
tr -d '\r' < "$LOG" | grep -av '^\s*$'
echo "== COM1 (com1.log)"
tr -d '\r' < "$COM1_LOG" | grep -av '^\s*$'
exit $rc
