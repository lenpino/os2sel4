#!/usr/bin/env bash
# Integration test of the SM image (Spec SM, R4; D-218, D-247; B only): the
# mutex semaphores with real threads, their deadlines and the alarm
# (test/sm/README.md).
#
# Usage: scripts/test-sm.sh B
#   B   macOS, VMware Fusion with the S1 mechanism (serial logs); 120 s limit.
#       There is no VT-x in A.
#
# Requires the image of scripts/build.sh B sm. Exits with code 0 when
# scripts/sm_comprobar.py accepts COM2 (serial.log) and COM1 (com1.log):
# the servers ready, SEMMTX.EXE, SEMMTXU.EXE (exit 33, D-210) and SEMTEST.EXE
# ended, each followed by «os2: sem esperas=0 alarma=0 banco=0», the counters of memory back in the last line
# of statistics, «os2: arranque terminado» and the COM1 lines of the cases
# (exact counter, deadlines answered 640, the 200 races of case 10 and the cases
# of R5); then the lines of SEMMTX and SEMMTXU must match their ArcaOS references
# (test/fixtures/s0/SEMMTX.txt and SEMMTX-UNO.txt, with test/s0/semmtx/reglas.txt).

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba SM solo existe en B (use: scripts/test-sm.sh B)"

in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-sm/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-sm/os2sel4.iso; ejecute scripts/build.sh B sm"
VM_DIR="$ROOT/out/B-sm/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-sm/serial.log"
COM1_LOG="$ROOT/out/B-sm/com1.log"

comprobar() {
    python3 "$ROOT/scripts/sm_comprobar.py" "$LOG" "$COM1_LOG"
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
                # SEMMTX.EXE (run 1) and SEMMTXU.EXE (run 2) are the dual probe of the
                # mutex semaphores: their lines against the ArcaOS references (R5).
                python3 "$ROOT/scripts/s0-compare.py" --ocurrencia 1 "$ROOT/test/fixtures/s0/SEMMTX.txt" "$COM1_LOG" >&2 || return 1
                python3 "$ROOT/scripts/s0-compare.py" --ocurrencia 2 "$ROOT/test/fixtures/s0/SEMMTX-UNO.txt" "$COM1_LOG" >&2 || return 1
                echo "test-sm: $salida, en $((SECONDS - start)) s"
                return 0
            fi
        fi
        if [ "$rc" -eq 2 ]; then
            conservar_intento "$salida" "$LOG" "$COM1_LOG" | sed "s/^/test-sm: /" >&2
            sleep 2
            echo "test-sm: $(comprobar || true)" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-sm: no aparecieron las líneas esperadas en $timeout s: $salida" >&2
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
