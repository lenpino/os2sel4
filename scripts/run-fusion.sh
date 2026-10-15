#!/usr/bin/env bash
# Arranca la configuración B en VMware Fusion y espera la sonda VT-x
# (Spec S1, R7).
#
# Uso: scripts/run-fusion.sh [--gdb]
#   (sin opciones)  genera el .vmx, arranca la VM con vmrun, espera la línea
#                   «VTX ...» en serial.log durante 60 s como máximo y apaga
#                   la VM.
#   --gdb           arranca la VM y la deja corriendo para scripts/gdb-B.sh
#                   (stub en el puerto 8864). Se apaga con
#                   "$VMRUN" stop out/B/vm/os2sel4.vmx hard.
#
# Corre en macOS. vmrun se toma de VMRUN (por omisión, el de Fusion).
# Termina con código 0 si aparecen «S1 OK B» y la línea de la sonda.
# serial.log es COM2 (kernel y depuración); COM1 va a com1.log (Spec S7, D-61).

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
    # El kernel exige EPT (sin EPT no arranca con VT-x) y avisa si no hay VPID.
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
