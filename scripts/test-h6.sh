#!/usr/bin/env bash
# Integration test of the h6 image (Spec H6, R8; B only): one run of the
# acceptance program H6.EXE (test/h6/README.md).
#
# Usage: scripts/test-h6.sh B
#   B   macOS, VMware Fusion with the S1 mechanism; 120 s limit. There is no
#       VT-x in A.
#
# Requires the image of scripts/build.sh B h6. COM1 is a Unix socket, as in
# test-h6s.sh: scripts/h6s_puente.py connects to it, writes com1.log and
# sends the keys when H6.EXE draws its list of keys. Exits with code 0 when
# scripts/h6_comprobar.py accepts COM2 (serial.log) and COM1 (com1.log):
# H6.EXE ended with code 0 and COM1 decodes to the expected final screen.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba h6 solo existe en B (use: scripts/test-h6.sh B)"

in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-h6/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-h6/os2sel4.iso; ejecute scripts/build.sh B h6"
VM_DIR="$ROOT/out/B-h6/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-h6/serial.log"
COM1_LOG="$ROOT/out/B-h6/com1.log"
SOCK="$ROOT/out/B-h6/com1.sock"

esperar() {
    local timeout=$1 start=$SECONDS salida rc
    while [ $((SECONDS - start)) -lt "$timeout" ]; do
        rc=0
        salida=$(python3 "$ROOT/scripts/h6_comprobar.py" "$LOG" "$COM1_LOG") || rc=$?
        if [ "$rc" -eq 0 ]; then
            sleep 1
            rc=0
            salida=$(python3 "$ROOT/scripts/h6_comprobar.py" "$LOG" "$COM1_LOG") || rc=$?
            if [ "$rc" -eq 0 ]; then
                time_ok "$LOG" "$CONFIG" >&2 || return 1
                echo "test-h6: $salida, en $((SECONDS - start)) s"
                return 0
            fi
        fi
        if [ "$rc" -eq 2 ]; then
            echo "test-h6: $salida" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-h6: no terminó en $timeout s: $salida" >&2
    return 1
}

if "$VMRUN" -T fusion list | grep -qF "$VMX"; then
    "$VMRUN" -T fusion stop "$VMX" hard
fi
rm -rf "$VM_DIR"
mkdir -p "$VM_DIR"
rm -f "$LOG" "$COM1_LOG" "$SOCK"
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
python3 "$ROOT/scripts/h6s_puente.py" "$SOCK" "$COM1_LOG" "$LOG" h6 &
PUENTE_PID=$!
trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true; kill "$PUENTE_PID" 2>/dev/null || true' EXIT
rc=0
esperar 120 || rc=$?
echo "== COM2 (serial.log)"
tr -d '\r' < "$LOG" | grep -av '^\s*$'
exit $rc
