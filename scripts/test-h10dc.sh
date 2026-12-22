#!/usr/bin/env bash
# The gate of H10d (Spec H10, H10d, section 4; D-348, 7; B only): the image
# h10dc in VMware Fusion.
#
# Usage: scripts/test-h10dc.sh B
#   B   macOS, VMware Fusion with the S1 mechanism (serial log); 1800 s
#       limit.
#
# Requires the image of scripts/build.sh B h10dc. Exits with code 0 if the
# markers of serial.log (COM2), the lines starting with «S3 servidor » or
# «H10DC caso », «H10DC resultado » and «H10DC OK», are exactly the six
# servers ready, the three cases of h10dctest and «H10DC resultado igual»,
# and if no line starts with «H10DC FALLA», «H10DC fallo», «memoria: »
# (other than the budgets line), «objetos: », «consola: » nor «srvloop: »,
# nor is a «monitor: » line other than those of the gate («monitor: compuerta
# »). h10dctest judges the counters of the monitor; the «monitor: compuerta
# diferencia» lines are expected only in case 3 (the negative control), and
# the script checks that every one of them falls between «H10DC caso 2 OK»
# and «H10DC caso 3 OK». Copies serial.log to out/B-h10dc/serial-<n>.log,
# numbered, so that every attempt is kept.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la compuerta de H10d solo existe en B (use: scripts/test-h10dc.sh B)"

ESPERADO="S3 servidor time listo
S3 servidor memory listo
S3 servidor objects listo
S3 servidor proc listo
S3 servidor console listo
S3 servidor os2 listo
H10DC caso 1 OK
H10DC resultado igual
H10DC caso 2 OK
H10DC caso 3 OK
H10DC OK B"

marcadores() {
    tr -d '\r' < "$1" | grep -aE '^(S3 servidor |H10DC caso [0-9] OK|H10DC resultado |H10DC OK)' || true
}

# I-11: only complete lines, those that end in LF.
completas() {
    tr -d '\r' < "$1" | perl -ne 'print if /\n\z/'
}

fallo() {
    completas "$1" | sin_presupuestos |
        grep -aE -m1 '^(H10DC FALLA|H10DC fallo|memoria: |objetos: |consola: |srvloop: |S3 FALLO SERVIDOR|S3 arranque detenido|S3 FALLA)' ||
        completas "$1" | grep -a '^monitor: ' | grep -av -m1 '^monitor: compuerta ' || true
}

# The differences of the comparison appear only in case 3, the negative control.
diferencias_ok() {
    python3 - "$1" <<'PY'
import sys
lineas = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "").split("\n")
c2 = lineas.index("H10DC caso 2 OK")
c3 = lineas.index("H10DC caso 3 OK")
dif = [i for i, l in enumerate(lineas) if l.startswith("monitor: compuerta diferencia ")]
fuera = [i for i in dif if not c2 < i < c3]
if fuera or len(dif) != 1:
    print(f"test-h10dc: líneas de diferencia fuera del control negativo o en número distinto de 1: {len(dif)}")
    sys.exit(1)
PY
}

completo() {
    [ "$(marcadores "$1")" = "$ESPERADO" ]
}

in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-h10dc/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-h10dc/os2sel4.iso; ejecute scripts/build.sh B h10dc"
VM_DIR="$ROOT/out/B-h10dc/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-h10dc/serial.log"
COM1_LOG="$ROOT/out/B-h10dc/com1.log"

esperar() {
    local timeout=$1 start=$SECONDS f
    while [ $((SECONDS - start)) -lt "$timeout" ]; do
        f=$(fallo "$LOG")
        if [ -n "$f" ]; then
            sleep 2
            echo "test-h10dc: $f" >&2
            return 1
        fi
        if completo "$LOG"; then
            sleep 1
            f=$(fallo "$LOG")
            if [ -z "$f" ] && completo "$LOG"; then
                time_ok "$LOG" "$CONFIG" >&2 || return 1
                diferencias_ok "$LOG" >&2 || return 1
                echo "test-h10dc: «H10DC OK B» con los tres casos, en $((SECONDS - start)) s"
                return 0
            fi
        fi
        sleep 2
    done
    echo "test-h10dc: no aparecieron las líneas esperadas en $timeout s" >&2
    echo "--- marcadores:" >&2
    marcadores "$LOG" >&2
    return 1
}

guardar() {
    local n=1
    while [ -e "$ROOT/out/B-h10dc/serial-$n.log" ]; do
        n=$((n + 1))
    done
    cp "$LOG" "$ROOT/out/B-h10dc/serial-$n.log"
    echo "test-h10dc: registro guardado en out/B-h10dc/serial-$n.log"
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
esperar 1800 || rc=$?
guardar
tr -d '\r' < "$LOG" | grep -aE '^(H10DC|monitor: compuerta fin)' || true
exit $rc
