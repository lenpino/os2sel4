#!/usr/bin/env bash
# Integration test of the S6b image (Spec S6b, R8; milestone 4).
#
# Usage: scripts/test-s6b.sh B [--hasta N]
#   B   macOS, VMware Fusion with the S1 mechanism (serial logs); 60 s limit.
#       There is no VT-x in A.
#   --hasta N   checks only the cases 1 to N (3, 17 or 19) of the startup
#               list; for an image built with a shorter list (19 by default)
#
# Requires the image of scripts/build.sh B s6b. Exits with code 0 if COM2
# (serial.log) has, in order, the four «S3 servidor … listo», and for every
# case its «os2: exec … hmod=<n>», its «os2: fin …» or «os2: carga … falla …» line
# and the counters of the server (os2: estadisticas), then «os2: arranque
# terminado»; if the counters come back to their values after every case
# (empty handle table, same floor of the shared arena after the first round
# of HELLO.EXE); if COM1 has one «Hola desde OS/2 sobre seL4» per round,
# the entry state of ENTRADA.EXE follows D-37 and D-150 and INITFAIL.EXE
# writes nothing; and if no line starts with «memoria: » (other than the budgets line, Spec S10), «objetos: » nor
# «consola: » (scripts/s6b_comprobar.py). With all the cases, the outputs of
# the S0 probes ENTRADA (case 4), DLLENT (case 7), DLLENTP (case 8, the
# PROPIA mode of DLLENT), ALLOCORD (case 9) and EXEPACK (case 10) must also
# match their references of test/fixtures/s0/ (scripts/s0-compare.py; Spec
# S6b, E7, E10 and E11). Case 11 (WNULO.EXE) ends with an exception and case
# 12 (WCERO.EXE) with code 0 (D-172). Cases 13 and 14 (EXEPK1.EXE and
# EXEPK2.EXE) must write the same as EXEPACK.EXE: they are compared with the
# references EXEPACK-1 and EXEPACK-2; cases 15 to 17 (EXEPAKG.EXE, EXEPKG1.EXE
# and EXEPKG2.EXE), with EXEPACK-G, -G1 and -G2 (Spec S6a-2, R4). Case 18
# (TIEMPO.EXE) is compared with the reference TIEMPO, with the rules minimo
# and desvio of ST; case 19 (TIEMPOS.EXE, DosSleep(0) and DosSleep(50)) is
# checked by s6b_comprobar.py against that reference (Spec ST, R5).

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba S6b solo existe en B (use: scripts/test-s6b.sh B)"
HASTA=19
if [ "${2:-}" = --hasta ]; then
    HASTA=${3:-}
    case "$HASTA" in 3|17|19) ;; *) die "--hasta admite 3, 17 o 19" ;; esac
fi

in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-s6b/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-s6b/os2sel4.iso; ejecute scripts/build.sh B s6b"
[ -x "$ROOT/out/tools/lxdump" ] || die "falta out/tools/lxdump; ejecute scripts/build.sh B s6b"
VM_DIR="$ROOT/out/B-s6b/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-s6b/serial.log"
COM1_LOG="$ROOT/out/B-s6b/com1.log"

# lxdump of the guest modules (the binary is Linux: it runs in the container).
container_run sh -c "out/tools/lxdump out/guest/DOSCALLS.DLL > out/B-s6b/doscalls.lxdump && \
    out/tools/lxdump out/s0/ENTRADA.EXE > out/B-s6b/entrada.lxdump"

comprobar() {
    python3 "$ROOT/scripts/s6b_comprobar.py" "$LOG" "$COM1_LOG" "$HASTA" \
        "$ROOT/out/B-s6b/doscalls.lxdump" "$ROOT/out/B-s6b/entrada.lxdump"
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
                echo "test-s6b: casos 1 a $HASTA y «os2: arranque terminado» en orden, sin fugas, en $((SECONDS - start)) s"
                return 0
            fi
        fi
        if [ "$rc" -eq 2 ]; then
            conservar_intento "$salida" "$LOG" "$COM1_LOG" | sed "s/^/test-s6b: /" >&2
            sleep 2
            echo "test-s6b: $(comprobar || true)" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-s6b: no aparecieron las líneas esperadas en $timeout s" >&2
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
if [ "$rc" -eq 0 ] && [ "$HASTA" -ge 17 ]; then
    echo "== S0 (referencias de ArcaOS)"
    # reference [occurrence]: DLLENT runs twice (DLLENT.EXE and DLLENTP.EXE),
    # EXEPACK six times (EXEPACK.EXE, EXEPK1.EXE, EXEPK2.EXE, EXEPAKG.EXE,
    # EXEPKG1.EXE and EXEPKG2.EXE) and TIEMPO twice (TIEMPO.EXE, compared, and
    # TIEMPOS.EXE, checked by s6b_comprobar.py).
    casos=(ENTRADA DLLENT:1 DLLENT-PROPIA:2 ALLOCORD EXEPACK:1 EXEPACK-1:2 EXEPACK-2:3
        EXEPACK-G:4 EXEPACK-G1:5 EXEPACK-G2:6)
    [ "$HASTA" -ge 18 ] && casos+=(TIEMPO:1)
    for caso in "${casos[@]}"; do
        ref=${caso%%:*}
        ocurrencia=()
        [ "$ref" != "$caso" ] && ocurrencia=(--ocurrencia "${caso#*:}")
        python3 "$ROOT/scripts/s0-compare.py" ${ocurrencia[@]+"${ocurrencia[@]}"} \
            "$ROOT/test/fixtures/s0/$ref.txt" "$COM1_LOG" || rc=1
    done
fi
exit $rc
