#!/usr/bin/env bash
# Run of the n4 image (Spec H5, R3 of H5b; D-258; B only): the three
# third-party programs of N4 (test/n4/README.md). N4 is an informative
# inventory (D-258, 4): the run is complete when «os2: arranque terminado»
# appears in COM2, whatever the programs did; nothing about their result is
# checked here. docs/revisiones/hito5-utilidad.md compares the logs with the
# ArcaOS run.
#
# Usage: scripts/test-n4.sh B
#   B   macOS, VMware Fusion with the S1 mechanism (serial logs); 120 s limit.
#
# Requires the image of scripts/build.sh B n4. Exits with 0 when the boot
# ended, 1 otherwise. Prints COM2 and COM1.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la imagen n4 solo existe en B (use: scripts/test-n4.sh B)"

in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-n4/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-n4/os2sel4.iso; ejecute scripts/build.sh B n4"
VM_DIR="$ROOT/out/B-n4/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-n4/serial.log"
COM1_LOG="$ROOT/out/B-n4/com1.log"

esperar() {
    local timeout=$1 start=$SECONDS
    while [ $((SECONDS - start)) -lt "$timeout" ]; do
        if tr -d '\r' < "$LOG" | grep -a '^os2: arranque terminado$' >/dev/null; then
            sleep 2
            echo "test-n4: arranque terminado en $((SECONDS - start)) s"
            return 0
        fi
        sleep 1
    done
    echo "test-n4: no apareció «os2: arranque terminado» en $timeout s" >&2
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
