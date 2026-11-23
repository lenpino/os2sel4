#!/usr/bin/env bash
# Integration test of the h6bk image (Spec H6b, R7; B only): the dual VIOKBD,
# VIOKBDD.EXE, VIOKBDM.EXE and VIOKBD9.EXE (test/h6bk/README.md).
#
# Usage: scripts/test-h6bk.sh B
#   B   macOS, VMware Fusion with the S1 mechanism; COM1 is a Unix socket
#       served by scripts/h6s_puente.py in its h6bk mode, which sends a key
#       for every read with wait of the probe; 600 s limit.
#
# Requires the image of scripts/build.sh B h6bk. Waits until
# scripts/h6bk_comprobar.py accepts COM2 and has written the three outputs in
# out/B-h6bk/salidas/, then compares them with the ArcaOS run in a window:
# scripts/s0-compare.py for VIOKBDD (rules of test/s0/viokbd/reglas.txt) and
# scripts/viokbd_pares.py for the pairs of VIOKBDM and VIOKBD9.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba h6bk solo existe en B (use: scripts/test-h6bk.sh B)"

in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-h6bk/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-h6bk/os2sel4.iso; ejecute scripts/build.sh B h6bk"
VM_DIR="$ROOT/out/B-h6bk/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-h6bk/serial.log"
COM1_LOG="$ROOT/out/B-h6bk/com1.log"
SOCK="$ROOT/out/B-h6bk/com1.sock"
SALIDAS="$ROOT/out/B-h6bk/salidas"

esperar() {
    local timeout=$1 start=$SECONDS salida rc
    while [ $((SECONDS - start)) -lt "$timeout" ]; do
        rc=0
        salida=$(python3 "$ROOT/scripts/h6bk_comprobar.py" "$LOG" "$SALIDAS") || rc=$?
        if [ "$rc" -eq 0 ]; then
            time_ok "$LOG" "$CONFIG" >&2 || return 1
            echo "$salida"
            echo "test-h6bk: corrida completa en $((SECONDS - start)) s"
            return 0
        fi
        if [ "$rc" -eq 2 ]; then
            echo "test-h6bk: $salida" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-h6bk: no terminó en $timeout s: $salida" >&2
    return 1
}

if "$VMRUN" -T fusion list | grep -qF "$VMX"; then
    "$VMRUN" -T fusion stop "$VMX" hard
fi
rm -rf "$VM_DIR"
mkdir -p "$VM_DIR"
rm -f "$LOG" "$COM1_LOG" "$SOCK"
rm -rf "$SALIDAS"
mkdir -p "$SALIDAS"
# COM1 as a Unix socket served by Fusion (Spec H6, R6), as in test-h6s.sh.
sed -e "s|@ISO@|$ISO|" -e "s|@SERIAL_LOG@|$LOG|" \
    -e 's|^serial0.fileType = "file"$|serial0.fileType = "pipe"|' \
    -e "s|^serial0.fileName = \"@COM1_LOG@\"$|serial0.fileName = \"$SOCK\"|" \
    "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$VMX"
echo 'serial0.pipe.endPoint = "server"' >> "$VMX"
grep -q "^serial0.fileName = \"$SOCK\"$" "$VMX" || die "no se pudo poner COM1 como socket en $VMX"
grep -q '^serial0.pipe.endPoint = "server"$' "$VMX" || die "no se pudo poner COM1 como socket en $VMX"
echo "Fusion: $("$VMRUN" | grep -m1 'vmrun version')"
"$VMRUN" -T fusion start "$VMX" nogui
touch "$LOG" "$COM1_LOG"
python3 "$ROOT/scripts/h6s_puente.py" "$SOCK" "$COM1_LOG" "$LOG" h6bk > "$ROOT/out/B-h6bk/puente.log" &
PUENTE_PID=$!
trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true; kill "$PUENTE_PID" 2>/dev/null || true' EXIT
rc=0
esperar 600 || rc=$?
if [ "$rc" -eq 0 ]; then
    echo "== VIOKBDD frente a ArcaOS"
    python3 "$ROOT/scripts/s0-compare.py" "$ROOT/test/fixtures/s0/VIOKBD-DUAL.txt" "$SALIDAS/VIOKBDD.TXT" || rc=$?
    echo "== pares de VIOKBDM y VIOKBD9 frente a ArcaOS"
    python3 "$ROOT/scripts/viokbd_pares.py" "$SALIDAS/VIOKBDM.TXT" "$SALIDAS/VIOKBD9.TXT" || rc=$?
fi
echo "== puente"
cat "$ROOT/out/B-h6bk/puente.log" | tail -5
exit $rc
