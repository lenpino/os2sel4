#!/usr/bin/env bash
# Integration test of the h5 image (Spec H5, «H5b: aceptación»; D-226,
# D-257; B only): three runs of HITO5.EXE in the same boot
# (test/h5/README.md).
#
# Usage: scripts/test-h5.sh B
#   B   macOS, VMware Fusion with the S1 mechanism (serial logs); 120 s limit.
#       There is no VT-x in A.
#
# Requires the image of scripts/build.sh B h5. Exits with code 0 when
# scripts/h5_comprobar.py accepts COM2 (serial.log) and COM1 (com1.log)
# (criteria 2 and 4) and then scripts/h5-compare.py --os2sel4 --corridas N
# accepts both against the ArcaOS reference (criteria 1 and 3). N is the
# length of the startup list of test/h5/servers.toml.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba h5 solo existe en B (use: scripts/test-h5.sh B)"

in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-h5/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-h5/os2sel4.iso; ejecute scripts/build.sh B h5"
VM_DIR="$ROOT/out/B-h5/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-h5/serial.log"
COM1_LOG="$ROOT/out/B-h5/com1.log"
REFERENCIA="$ROOT/docs/investigacion/h5/2026-11-13"   # D-259 (6)
CORRIDAS=$(python3 -c 'import sys, tomllib
s = tomllib.load(open(sys.argv[1], "rb"))["server"]
print(len(next(x["startup"] for x in s if "startup" in x)))' "$ROOT/test/h5/servers.toml")

# 0, 1 (incomplete) or 2 (failure), like the checkers of the other images:
# h5-compare.py only runs once h5_comprobar.py found the runs complete.
comprobar() {
    local salida comparacion rc=0
    salida=$(python3 "$ROOT/scripts/h5_comprobar.py" "$LOG" "$COM1_LOG") || rc=$?
    if [ "$rc" -ne 0 ]; then
        echo "$salida"
        return "$rc"
    fi
    comparacion=$(python3 "$ROOT/scripts/h5-compare.py" "$REFERENCIA" --os2sel4 "$COM1_LOG" "$LOG" \
        --corridas "$CORRIDAS" 2>&1) || { echo "$comparacion" | tr '\n' ' '; return 2; }
    echo "$salida; $comparacion"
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
                echo "test-h5: $salida, en $((SECONDS - start)) s"
                return 0
            fi
        fi
        if [ "$rc" -eq 2 ]; then
            conservar_intento "$salida" "$LOG" "$COM1_LOG" | sed "s/^/test-h5: /" >&2
            sleep 2
            echo "test-h5: $(comprobar || true)" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-h5: no aparecieron las líneas esperadas en $timeout s: $salida" >&2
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
