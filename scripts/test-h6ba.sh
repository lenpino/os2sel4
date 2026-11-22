#!/usr/bin/env bash
# Integration test of the h6ba image (Spec H6b, R6; D-274; B only): the test
# of the segmented ABI, ABI16.EXE and its six fault variants
# (test/h6ba/README.md).
#
# Usage: scripts/test-h6ba.sh B
#   B   macOS, VMware Fusion with the S1 mechanism (serial logs); 90 s limit.
#
# Requires the image of scripts/build.sh B h6ba. Exits with code 0 when
# scripts/h6ba_comprobar.py accepts COM2 (serial.log).

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba h6ba solo existe en B (use: scripts/test-h6ba.sh B)"

in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-h6ba/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-h6ba/os2sel4.iso; ejecute scripts/build.sh B h6ba"
VM_DIR="$ROOT/out/B-h6ba/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-h6ba/serial.log"
COM1_LOG="$ROOT/out/B-h6ba/com1.log"

esperar() {
    local timeout=$1 start=$SECONDS salida rc
    while [ $((SECONDS - start)) -lt "$timeout" ]; do
        rc=0
        salida=$(python3 "$ROOT/scripts/h6ba_comprobar.py" "$LOG") || rc=$?
        if [ "$rc" -eq 0 ]; then
            time_ok "$LOG" "$CONFIG" >&2 || return 1
            echo "$salida"
            echo "test-h6ba: correcto en $((SECONDS - start)) s"
            return 0
        fi
        if [ "$rc" -eq 2 ]; then
            echo "$salida" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-h6ba: no terminó en $timeout s: $salida" >&2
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
esperar 90 || rc=$?
echo "== COM2 (serial.log)"
tr -d '\r' < "$LOG" | grep -av '^\s*$'
exit $rc
