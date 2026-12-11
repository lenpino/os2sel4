#!/usr/bin/env bash
# Run of the measurement image h6bm (Spec H6b, R6; D-279, 4; B only):
# SLEEPMED.EXE and VIOMED.EXE (test/h6bm/README.md). Reports only: there is no
# threshold.
#
# Usage: scripts/test-h6bm.sh B <label>
#   B       macOS, VMware Fusion with the S1 mechanism (serial logs); 300 s limit.
#   label   name of the run, for example «R6-1» or «01a372a-2»: the logs are
#           kept as out/h6bm-corridas/<label>.serial.log and .com1.log.
#
# H6BM_ISO chooses another ISO, for example the one built from an earlier
# commit in a worktree (test/h6bm/README.md); by default out/B-h6bm/os2sel4.iso.
# Waits for «os2: arranque terminado» on COM2 with no failure of a server
# (the lists of scripts/s12_comprobar.py) and every program ended with code
# 0, then prints the summary of scripts/h6bm_medidas.py for this run.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
ETIQUETA=${2:-}
[ "$CONFIG" = B ] || die "la medición h6bm solo existe en B (use: scripts/test-h6bm.sh B <etiqueta>)"
[ -n "$ETIQUETA" ] || die "falta la etiqueta de la corrida (use: scripts/test-h6bm.sh B <etiqueta>)"

in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO=${H6BM_ISO:-"$ROOT/out/B-h6bm/os2sel4.iso"}
[ -f "$ISO" ] || die "falta $ISO; ejecute scripts/build.sh B h6bm"
ISO="$(cd "$(dirname "$ISO")" && pwd)/$(basename "$ISO")"   # the .vmx needs an absolute path
VM_DIR="$ROOT/out/B-h6bm/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-h6bm/serial.log"
COM1_LOG="$ROOT/out/B-h6bm/com1.log"
CORRIDAS="$ROOT/out/h6bm-corridas"   # outside out/B-h6bm, which build.sh empties

# 0 done, 1 not yet, 2 failure.
comprobar() {
    # No pipes ending in grep -q (BUG-015): with pipefail, the grep before it
    # gets SIGPIPE when grep -q stops at the first line it selects, which is
    # exactly the failure case. The selected lines go to a variable first,
    # with their CR: the second pattern accepts it before the end of line.
    local lineas
    lineas=$(grep -aE '^(memoria|objetos|consola|srvloop|monitor): |os2: carga .* falla|motivo=excepcion' "$LOG") || true
    if [ -n "$lineas" ] && grep -avq '^memoria: presupuestos pool=' <<< "$lineas"; then
        echo "error en COM2"
        return 2
    fi
    lineas=$(grep -a 'os2: fin pid=' "$LOG") || true
    if [ -n "$lineas" ] && grep -avqE $'motivo=exit codigo=0\r?$' <<< "$lineas"; then
        echo "un programa no terminó con código 0"
        return 2
    fi
    if tr -d '\r' < "$LOG" | grep -a 'os2: arranque terminado' >/dev/null; then
        echo "mediciones terminadas"
        return 0
    fi
    echo "esperando las mediciones"
    return 1
}

esperar() {
    local timeout=$1 start=$SECONDS salida rc
    while [ $((SECONDS - start)) -lt "$timeout" ]; do
        rc=0
        salida=$(comprobar) || rc=$?
        if [ "$rc" -eq 0 ]; then
            time_ok "$LOG" "$CONFIG" >&2 || return 1
            echo "test-h6bm: $salida en $((SECONDS - start)) s"
            return 0
        fi
        if [ "$rc" -eq 2 ]; then
            echo "test-h6bm: $salida" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-h6bm: no aparecieron las líneas esperadas en $timeout s: $salida" >&2
    return 1
}

if "$VMRUN" -T fusion list | grep -qF "$VMX"; then
    "$VMRUN" -T fusion stop "$VMX" hard
fi
rm -rf "$VM_DIR"
mkdir -p "$VM_DIR" "$CORRIDAS"
rm -f "$LOG" "$COM1_LOG"
sed -e "s|@ISO@|$ISO|" -e "s|@SERIAL_LOG@|$LOG|" -e "s|@COM1_LOG@|$COM1_LOG|" \
    "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$VMX"
echo "Fusion: $("$VMRUN" | grep -m1 'vmrun version')"
echo "ISO: $ISO"
"$VMRUN" -T fusion start "$VMX" nogui
trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true' EXIT
touch "$LOG" "$COM1_LOG"
rc=0
esperar 300 || rc=$?
cp "$LOG" "$CORRIDAS/$ETIQUETA.serial.log"
cp "$COM1_LOG" "$CORRIDAS/$ETIQUETA.com1.log"
echo "== COM1 (com1.log)"
tr -d '\r' < "$COM1_LOG" | grep -av '^\s*$'
[ "$rc" -eq 0 ] && python3 "$ROOT/scripts/h6bm_medidas.py" "$CORRIDAS/$ETIQUETA"
exit $rc
