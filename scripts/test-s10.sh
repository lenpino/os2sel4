#!/usr/bin/env bash
# Integration test of the S10 image (Spec S10; B only).
#
# Usage: scripts/test-s10.sh B
#   B   macOS, VMware Fusion with the S1 mechanism (serial logs); 60 s limit.
#       There is no VT-x in A.
#
# Requires the image of scripts/build.sh B s10. Exits with code 0 when
# scripts/s10_comprobar.py accepts COM2 (serial.log) and COM1 (com1.log): the
# servers ready, every case of the startup list with its expected end
# (test/s10/README.md) and «os2: arranque terminado», with no error line; and
# if the COM1 lines of TLML.EXE (case 2, R6) and of QUERYMEM.EXE (case 3,
# R6b) match the references test/fixtures/s0/TLM-LOCAL.txt and QUERYMEM.txt
# (scripts/s0-compare.py, with the desvio rule of 0x20000000), those of
# TLM.EXE, HILOS.EXE, HILOSU.EXE and HILOSR.EXE (cases 8 to 11, R10) match
# TLM.txt, HILOS.txt, HILOS-UNO.txt and HILOS-RETORNO.txt, and the sizes
# of the EXE objects of QUERYMEM, compared with ArcaOS too,
# match the vsize of the same binary (scripts/querymem_tamanos.py).

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba S10 solo existe en B (use: scripts/test-s10.sh B)"

in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-s10/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-s10/os2sel4.iso; ejecute scripts/build.sh B s10"
VM_DIR="$ROOT/out/B-s10/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-s10/serial.log"
COM1_LOG="$ROOT/out/B-s10/com1.log"

comprobar() {
    python3 "$ROOT/scripts/s10_comprobar.py" "$LOG" "$COM1_LOG"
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
                # TLM runs twice (TLML.EXE and TLM.EXE) and HILOS four
                # times (HILOS.EXE, HILOSU.EXE, HILOSR.EXE and HILOSF.EXE); R10.
                python3 "$ROOT/scripts/s0-compare.py" --ocurrencia 1 "$ROOT/test/fixtures/s0/TLM-LOCAL.txt" "$COM1_LOG" >&2 || return 1
                python3 "$ROOT/scripts/s0-compare.py" --ocurrencia 2 "$ROOT/test/fixtures/s0/TLM.txt" "$COM1_LOG" >&2 || return 1
                python3 "$ROOT/scripts/s0-compare.py" --ocurrencia 1 "$ROOT/test/fixtures/s0/HILOS.txt" "$COM1_LOG" >&2 || return 1
                python3 "$ROOT/scripts/s0-compare.py" --ocurrencia 2 "$ROOT/test/fixtures/s0/HILOS-UNO.txt" "$COM1_LOG" >&2 || return 1
                python3 "$ROOT/scripts/s0-compare.py" --ocurrencia 3 "$ROOT/test/fixtures/s0/HILOS-RETORNO.txt" "$COM1_LOG" >&2 || return 1
                python3 "$ROOT/scripts/s0-compare.py" --ocurrencia 4 "$ROOT/test/fixtures/s0/HILOS-NPFN.txt" "$COM1_LOG" >&2 || return 1
                python3 "$ROOT/scripts/s0-compare.py" "$ROOT/test/fixtures/s0/QUERYMEM.txt" "$COM1_LOG" >&2 || return 1
                python3 "$ROOT/scripts/querymem_tamanos.py" "$COM1_LOG" "$ROOT/out/s0/QUERYMEM.lxdump.txt" >&2 || return 1
                echo "test-s10: $salida, en $((SECONDS - start)) s"
                return 0
            fi
        fi
        if [ "$rc" -eq 2 ]; then
            conservar_intento "$salida" "$LOG" "$COM1_LOG" | sed "s/^/test-s10: /" >&2
            sleep 2
            echo "test-s10: $(comprobar || true)" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-s10: no aparecieron las líneas esperadas en $timeout s: $salida" >&2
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
