#!/usr/bin/env bash
# Integration test of the S13 image (Spec S13, R3; D-228, D-250, D-251; B
# only): the termination of DLLs with real threads (test/s13/README.md).
#
# Usage: scripts/test-s13.sh B
#   B   macOS, VMware Fusion with the S1 mechanism (serial logs); 120 s limit.
#       There is no VT-x in A.
#
# Requires the image of scripts/build.sh B s13. Exits with code 0 when
# scripts/s13_comprobar.py accepts COM2 (serial.log) and COM1 (com1.log): the
# six programs ended with their codes, the lines of D-228 of each one in the
# order of the spec, «os2: sem esperas=0 alarma=0 banco=0» and the tables of
# objects empty after every end, and the COM1 lines of the routines.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba S13 solo existe en B (use: scripts/test-s13.sh B)"

in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-s13/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-s13/os2sel4.iso; ejecute scripts/build.sh B s13"
VM_DIR="$ROOT/out/B-s13/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-s13/serial.log"
COM1_LOG="$ROOT/out/B-s13/com1.log"

comprobar() {
    python3 "$ROOT/scripts/s13_comprobar.py" "$LOG" "$COM1_LOG"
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
                echo "test-s13: $salida, en $((SECONDS - start)) s"
                return 0
            fi
        fi
        if [ "$rc" -eq 2 ]; then
            conservar_intento "$salida" "$LOG" "$COM1_LOG" | sed "s/^/test-s13: /" >&2
            sleep 2
            echo "test-s13: $(comprobar || true)" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-s13: no aparecieron las líneas esperadas en $timeout s: $salida" >&2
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
esperar 120 || rc=$?
echo "== COM2 (serial.log)"
tr -d '\r' < "$LOG" | grep -av '^\s*$'
echo "== COM1 (com1.log)"
tr -d '\r' < "$COM1_LOG" | grep -av '^\s*$'
exit $rc
