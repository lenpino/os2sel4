#!/usr/bin/env bash
# Integration test of the S10A image (Spec S10, R4; D-211; B only):
# exhaustion of the budgets of memory.
#
# Usage: scripts/test-s10a.sh B
#   B   macOS, VMware Fusion with the S1 mechanism (serial log); 300 s limit.
#       There is no guest space in A.
#
# Requires the image of scripts/build.sh B s10a. Exits with code 0 if the
# markers of serial.log (COM2), the lines starting with «S3 servidor »,
# «S10A caso », «S10A causa », «S10A contadores» or «S10A OK», are exactly
# the six servers ready, cases 1 to 5 of s10atest with the causes of their
# failures and «S10A OK B»; if memory logged its budgets once («memoria:
# presupuestos ...») with a critical reserve of 1000 objects and the quota of
# 24 frames (test/s10a/servers.toml); if case 4 logged separate critical
# reserve warnings for the LDT commit and the sentinel, between their own
# attempt and NO_MEMORY markers; since Spec S10 (R7), if the DosCreateThread of case
# 3 got a warning of an exhausted critical reserve between «S10A hilo de D:
# intento» and «S10A hilo de D: NO_MEMORY», and if the four «S10A hilo costo»
# lines of case 1 are there; and if no line starts with «S10A FALLA»,
# «objetos: », «consola: », «srvloop: » nor «monitor: », nor with «memoria: »
# other than the budgets and the warnings of an exhausted critical reserve.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba S10A solo existe en B (use: scripts/test-s10a.sh B)"

ESPERADO="S3 servidor time listo
S3 servidor memory listo
S3 servidor objects listo
S3 servidor proc listo
S3 servidor console listo
S3 servidor os2 listo
S10A causa A=cuota
S10A causa B=cuota
S10A causa B=cuota
S10A caso 1 OK
S10A causa C=ranuras
S10A caso 2 OK
S10A causa D=ranuras
S10A causa D=critica
S10A causa D=critica
S10A causa D=ranuras
S10A caso 3 OK
S10A caso 4 OK
S10A causa T=critica
S10A caso 5 OK
S10A contadores iniciales
S10A OK B"

marcadores() {
    tr -d '\r' < "$1" | grep -aE '^(S3 servidor |S10A caso |S10A causa |S10A contadores|S10A OK)' || true
}

# The budgets line and the separate LDT and sentinel failures in case 4.
presupuestos_ok() {
    python3 - "$1" <<'PY'
import re, sys
lineas = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "").split("\n")
p = [l for l in lineas if l.startswith("memoria: presupuestos ")]
if len(p) != 1 or not re.search(r" critica=1000,192406 cuota=24 ", p[0]):
    print(f"test-s10a: línea de presupuestos incorrecta: {p}")
    sys.exit(1)
def aviso_alta(etapa, recurso):
    inicio = f"S10A {etapa}: intento"
    fin = f"S10A {etapa}: NO_MEMORY"
    if lineas.count(inicio) != 1 or lineas.count(fin) != 1:
        sys.exit(f"test-s10a: marcadores incorrectos para {etapa}")
    i, j = lineas.index(inicio), lineas.index(fin)
    avisos = [l for l in lineas[i + 1:j] if l.startswith("memoria: reserva crítica agotada ")]
    if len(avisos) != 1 or f" para={recurso} " not in avisos[0]:
        sys.exit(f"test-s10a: agotamiento incorrecto en {etapa}: {avisos}")
    return i, j

_, fin_ldt = aviso_alta("LDT", "región interna")
inicio_centinela, _ = aviso_alta("centinela", "centinela")
if fin_ldt >= inicio_centinela:
    sys.exit("test-s10a: el caso 4 debe comprobar LDT antes del centinela")
# Spec S10, R7: DosCreateThread with the critical reserve exhausted (case 3).
i = lineas.index("S10A hilo de D: intento")
j = lineas.index("S10A hilo de D: NO_MEMORY")
if not any(l.startswith("memoria: reserva crítica agotada ") for l in lineas[i + 1:j]):
    print("test-s10a: DosCreateThread del caso 3 no dio el aviso de reserva crítica agotada")
    sys.exit(1)
costos = [l for l in lineas if l.startswith("S10A hilo costo ")]
if len(costos) != 4:
    print(f"test-s10a: se esperaban cuatro líneas «S10A hilo costo»: {costos}")
    sys.exit(1)
PY
}

completo() {
    [ "$(marcadores "$1")" = "$ESPERADO" ]
}

# Only complete lines: memory writes its warnings while the test reads the log.
completas() {
    tr -d '\r' < "$1" | perl -ne 'print if /\n\z/'
}

fallo() {
    completas "$1" | grep -aE -m1 '^(S10A FALLA|objetos: |consola: |srvloop: |monitor: |S3 FALLO SERVIDOR|S3 arranque detenido|S3 FALLA)' ||
        completas "$1" | grep -a '^memoria: ' | grep -av '^memoria: presupuestos ' |
        grep -av -m1 '^memoria: reserva crítica agotada ' || true
}

in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-s10a/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-s10a/os2sel4.iso; ejecute scripts/build.sh B s10a"
VM_DIR="$ROOT/out/B-s10a/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-s10a/serial.log"
COM1_LOG="$ROOT/out/B-s10a/com1.log"

esperar() {
    local timeout=$1 start=$SECONDS f
    while [ $((SECONDS - start)) -lt "$timeout" ]; do
        f=$(fallo "$LOG")
        if [ -n "$f" ]; then
            sleep 1
            echo "test-s10a: $f" >&2
            return 1
        fi
        if completo "$LOG"; then
            sleep 1
            f=$(fallo "$LOG")
            if [ -z "$f" ] && completo "$LOG"; then
                time_ok "$LOG" "$CONFIG" >&2 || return 1
                presupuestos_ok "$LOG" >&2 || return 1
                echo "test-s10a: «S10A OK B» con los cinco casos de agotamiento, en $((SECONDS - start)) s"
                return 0
            fi
        fi
        sleep 1
    done
    echo "test-s10a: no aparecieron las líneas esperadas en $timeout s" >&2
    echo "--- marcadores:" >&2
    marcadores "$LOG" >&2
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
esperar 300 || rc=$?
tr -d '\r' < "$LOG" | grep -av '^\s*$' | sed -n '/^S1 OK/,$p'
exit $rc
