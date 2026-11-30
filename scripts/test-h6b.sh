#!/usr/bin/env bash
# Integration test of the h6b image (Spec H6b, R3; D-275; B only): the dual
# LDT probe LDTD.EXE (test/h6b/README.md).
#
# Usage: scripts/test-h6b.sh B
#   B   macOS, VMware Fusion with the S1 mechanism (serial logs); 60 s limit.
#
# Requires the image of scripts/build.sh B h6b. Waits for «S0 LDTD.fin ok=1»
# on COM1 and «os2: arranque terminado» on COM2, with no line «os2: carga»
# that fails nor any exception of the monitor. Then, if the ArcaOS reference
# test/fixtures/s0/LDTD.txt exists, compares COM1 with it
# (scripts/s0-compare.py, rules of test/s0/ldtd/reglas.txt) and exits with
# its code; without the reference it exits with 3 after the logs.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba h6b solo existe en B (use: scripts/test-h6b.sh B)"

in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-h6b/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-h6b/os2sel4.iso; ejecute scripts/build.sh B h6b"
VM_DIR="$ROOT/out/B-h6b/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-h6b/serial.log"
COM1_LOG="$ROOT/out/B-h6b/com1.log"
REFERENCIA="$ROOT/test/fixtures/s0/LDTD.txt"

# 0 done, 1 not yet, 2 failure.
comprobar() {
    if tr -d '\r' < "$LOG" | grep -aE 'os2: carga .* falla|monitor: (excepción|error interno|selector)|motivo=excepcion' >/dev/null; then
        echo "error en COM2"
        return 2
    fi
    if tr -d '\r' < "$COM1_LOG" | grep -a '^S0 LDTD\.fin ok=1' >/dev/null &&
        tr -d '\r' < "$LOG" | grep -a 'os2: arranque terminado' >/dev/null; then
        echo "LDTD terminó"
        return 0
    fi
    echo "esperando LDTD"
    return 1
}

esperar() {
    local timeout=$1 start=$SECONDS salida rc
    while [ $((SECONDS - start)) -lt "$timeout" ]; do
        rc=0
        salida=$(comprobar) || rc=$?
        if [ "$rc" -eq 0 ]; then
            time_ok "$LOG" "$CONFIG" >&2 || return 1
            if [ ! -f "$REFERENCIA" ]; then
                echo "test-h6b: $salida en $((SECONDS - start)) s; falta la referencia $REFERENCIA" >&2
                return 3
            fi
            python3 "$ROOT/scripts/s0-compare.py" "$REFERENCIA" "$COM1_LOG" >&2 || return 1
            echo "test-h6b: $salida y coincide con la referencia, en $((SECONDS - start)) s"
            return 0
        fi
        if [ "$rc" -eq 2 ]; then
            conservar_intento "$salida" "$LOG" "$COM1_LOG" | sed "s/^/test-h6b: /" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-h6b: no aparecieron las líneas esperadas en $timeout s: $salida" >&2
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
esperar 60 || rc=$?
echo "== COM2 (serial.log)"
tr -d '\r' < "$LOG" | grep -av '^\s*$'
echo "== COM1 (com1.log)"
tr -d '\r' < "$COM1_LOG" | grep -av '^\s*$'
exit $rc
