#!/usr/bin/env bash
# Boots configuration B in VMware Fusion and waits for the VT-x probe
# (Spec S1, R7).
#
# Usage: scripts/run-fusion.sh [--gdb]
#   (no options)    generates the .vmx, starts the VM with vmrun, waits at most
#                   60 s for the «VTX ...» line in serial.log and powers the
#                   VM off.
#   --gdb           starts the VM and leaves it running for scripts/gdb-B.sh
#                   (stub on port 8864). Power it off with
#                   "$VMRUN" stop out/B/vm/os2sel4.vmx hard.
#
# Runs on macOS. vmrun is taken from VMRUN (by default, Fusion's).
# Exits with code 0 if «S1 OK B» and the probe line appear.
# serial.log is COM2 (kernel and debugging); COM1 goes to com1.log (Spec S7, D-61).

set -euo pipefail
source "$(dirname "$0")/common.sh"

in_container && die "run-fusion.sh corre en macOS"

GDB=0
case "${1:-}" in
    "") ;;
    --gdb) GDB=1 ;;
    *) die "opción desconocida «$1»" ;;
esac

VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «$VMRUN»"

ISO="$ROOT/out/B/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B/os2sel4.iso; ejecute scripts/build.sh B"

VM_DIR="$ROOT/out/B/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B/serial.log"
COM1_LOG="$ROOT/out/B/com1.log"
TIMEOUT=60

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

if [ "$GDB" = 1 ]; then
    echo "VM corriendo; stub de gdb en el puerto 8864 (scripts/gdb-B.sh)."
    echo "Consola en out/B/serial.log. Apagar: \"$VMRUN\" -T fusion stop \"$VMX\" hard"
    exit 0
fi

trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true' EXIT

START=$SECONDS
while [ $((SECONDS - START)) -lt "$TIMEOUT" ]; do
    if [ -f "$LOG" ] && grep -aq "^VTX " "$LOG"; then
        break
    fi
    sleep 1
done
ELAPSED=$((SECONDS - START))

[ -f "$LOG" ] && tr -d '\r' < "$LOG" | grep -av '^\s*$'
echo
if grep -aq "^S1 OK B" "$LOG" 2>/dev/null && grep -aq "^VTX " "$LOG"; then
    echo "run-fusion: sonda en $ELAPSED s: $(grep -a -m1 '^VTX ' "$LOG" | tr -d '\r')"
    # The kernel requires EPT (without EPT it does not boot with VT-x) and warns without VPID.
    echo "run-fusion: registro VT-x del kernel:"
    echo "  EPT: en uso"
    if grep -aq "VPIDs are not supported" "$LOG"; then
        echo "  VPID: no disponible"
    else
        echo "  VPID: en uso"
    fi
    grep -a "^vt-x:" "$LOG" | tr -d '\r' | sed 's/^/  /' || true
    exit 0
fi
echo "run-fusion: no aparecieron «S1 OK B» y la sonda en $TIMEOUT s" >&2
exit 1
