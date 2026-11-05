#!/usr/bin/env bash
# Integration test of the image s9p (Spec S9, R7): the OS/2 server of
# production in parallel mode.
#
# Usage: scripts/test-s9p.sh B
#   B   macOS, VMware Fusion with the S1 mechanism (serial logs); 60 s limit.
#       There is no VT-x in A.
#
# Requires the image of scripts/build.sh B s9p. Exits with code 0 if
# scripts/s9p_comprobar.py accepts COM2 and COM1 (16 processes launched at
# once, SYSINFQ.EXE and 15 HELLO.EXE; the 17th entry rejected with
# QUOTA_EXCEEDED and 16 processes alive; every end with its proc: fin; no
# leaks) and the lines of SYSINFQ.EXE in COM1 match the reference
# SYSINFO-Q31 with the documented deviations of os2sel4 (QSV 29 = 16, rules
# «desvio» of test/s0/sysinfo/reglas.txt). Since Spec ST (R6) it also prints
# the summary of the latency of the load in the loop (D-201,
# scripts/latencia.py), with no threshold: it does not change the result.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba s9p solo existe en B (use: scripts/test-s9p.sh B)"

in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-s9p/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-s9p/os2sel4.iso; ejecute scripts/build.sh B s9p"
VM_DIR="$ROOT/out/B-s9p/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-s9p/serial.log"
COM1_LOG="$ROOT/out/B-s9p/com1.log"

comprobar() {
    python3 "$ROOT/scripts/s9p_comprobar.py" "$LOG" "$COM1_LOG"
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
                echo "test-s9p: 16 procesos a la vez, el 17.º rechazado con 16 vivos, sin fugas, en $((SECONDS - start)) s"
                return 0
            fi
        fi
        if [ "$rc" -eq 2 ]; then
            conservar_intento "$salida" "$LOG" "$COM1_LOG" | sed "s/^/test-s9p: /" >&2
            sleep 2
            echo "test-s9p: $(comprobar || true)" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-s9p: no aparecieron las líneas esperadas en $timeout s" >&2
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
if [ "$rc" -eq 0 ]; then
    echo "== SYSINFQ.EXE frente a SYSINFO-Q31 (ArcaOS, con los desvíos documentados)"
    python3 "$ROOT/scripts/s0-compare.py" "$ROOT/test/fixtures/s0/SYSINFO-Q31.txt" "$COM1_LOG" || rc=1
    echo "== Latencia de la carga en el bucle (D-201; informativa, sin umbral)"
    python3 "$ROOT/scripts/latencia.py" "$LOG" || true
fi
exit $rc
