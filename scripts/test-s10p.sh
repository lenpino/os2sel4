#!/usr/bin/env bash
# Integration test of the S10P image (Spec S10, R2 and R3; D-204, D-205; B only).
#
# Usage: scripts/test-s10p.sh B
#   B   macOS, VMware Fusion with the S1 mechanism (serial log); 120 s limit.
#       There is no VT-x in A.
#
# Requires the image of scripts/build.sh B s10p. Exits with code 0 if the
# markers of serial.log (COM2), the lines starting with «S3 servidor »,
# «S10P caso », «S10P bloque » or «S10P OK», are exactly the six servers
# ready, cases 1 to 7 of s10ptest (case 3 with «S10P bloque tid=<t> sin
# cambios» for both threads: invariant of D-205, 4) and «S10P OK B»; if every
# «monitor: paginación tid=<t> cr0=<x> cr3=<x> cr4=<x>» line has CR0.PG and
# CR4.PSE set and CR3 equal to the per-thread block of its tid (0xF4000000 +
# tid × 0x4000), one line per thread that enters the guest (eleven: cases 1,
# 2, 4 and 5, both threads of case 3 and the five runs of case 7; the thread
# of case 6 has no block); if the five «S10P medida» lines of case 7 are
# there; if COM1 holds «S10P paginacion» and «S10P cruce»; and if no line
# starts with «S10P FALLA», «memoria: » (other than the budgets line, Spec S10), «objetos: », «consola: » nor
# «srvloop: », nor is a «monitor: » line other than those, the unknown VMCALL
# that case 1 causes on purpose and the rejected block of case 6.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba S10P solo existe en B (use: scripts/test-s10p.sh B)"

ESPERADO="S3 servidor time listo
S3 servidor memory listo
S3 servidor objects listo
S3 servidor proc listo
S3 servidor console listo
S3 servidor os2 listo
S10P caso 1 OK
S10P caso 2 OK
S10P bloque tid=1 sin cambios
S10P bloque tid=2 sin cambios
S10P caso 3 OK
S10P caso 4 OK
S10P caso 5 OK
S10P caso 6 OK
S10P caso 7 OK
S10P OK B"

marcadores() {
    tr -d '\r' < "$1" | grep -aE '^(S3 servidor |S10P caso |S10P bloque |S10P OK)' || true
}

# The paging lines of the monitor: PG and PSE set and CR3 = block of the tid.
paginacion_ok() {
    python3 - "$1" <<'PY'
import re, sys
lineas = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "").split("\n")
pat = re.compile(r"^monitor: paginación tid=(\d+) cr0=0x([0-9a-fA-F]+) cr3=0x([0-9a-fA-F]+) cr4=0x([0-9a-fA-F]+)$")
vistas, mal = 0, []
for l in lineas:
    if l.startswith("monitor: paginación "):
        vistas += 1
        m = pat.match(l)
        if not m:
            mal.append(l)
            continue
        tid, cr0, cr3, cr4 = int(m.group(1)), int(m.group(2), 16), int(m.group(3), 16), int(m.group(4), 16)
        if not cr0 & 0x80000000 or not cr4 & 0x10 or cr3 != 0xF4000000 + tid * 0x4000:
            mal.append(l)
if vistas != 11 or mal:
    print(f"test-s10p: líneas de paginación incorrectas ({vistas}): {mal}")
    sys.exit(1)
PY
}

completo() {
    [ "$(marcadores "$1")" = "$ESPERADO" ]
}

fallo() {
    tr -d '\r' < "$1" | sin_presupuestos | grep -aE -m1 '^(S10P FALLA|S10P fallo|memoria: |objetos: |consola: |srvloop: |S3 FALLO SERVIDOR|S3 arranque detenido|S3 FALLA)' ||
        tr -d '\r' < "$1" | grep -a '^monitor: ' | grep -av '^monitor: paginación ' |
        grep -avx 'monitor: VMCALL desconocido eax=0xffff0001 eip=0x10005' |
        grep -avx -m1 'monitor: bloque por hilo inválido pgdir=0x0 tlm=0x1bc00000' || true
}

in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-s10p/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-s10p/os2sel4.iso; ejecute scripts/build.sh B s10p"
VM_DIR="$ROOT/out/B-s10p/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-s10p/serial.log"
COM1_LOG="$ROOT/out/B-s10p/com1.log"

esperar() {
    local timeout=$1 start=$SECONDS f
    while [ $((SECONDS - start)) -lt "$timeout" ]; do
        f=$(fallo "$LOG")
        if [ -n "$f" ]; then
            sleep 1
            echo "test-s10p: $f" >&2
            return 1
        fi
        if completo "$LOG"; then
            sleep 1
            f=$(fallo "$LOG")
            if [ -z "$f" ] && completo "$LOG"; then
                time_ok "$LOG" "$CONFIG" >&2 || return 1
                paginacion_ok "$LOG" >&2 || return 1
                tr -d '\r' < "$COM1_LOG" | grep -aq '^S10P paginacion$' || { echo "test-s10p: falta «S10P paginacion» en COM1" >&2; return 1; }
                tr -d '\r' < "$COM1_LOG" | grep -aq '^S10P cruce$' || { echo "test-s10p: falta «S10P cruce» en COM1" >&2; return 1; }
                [ "$(tr -d '\r' < "$LOG" | grep -ac '^S10P medida ')" = 5 ] || { echo "test-s10p: faltan las cinco líneas «S10P medida»" >&2; return 1; }
                echo "test-s10p: «S10P OK B» con los siete casos y la paginación de once hilos, en $((SECONDS - start)) s"
                return 0
            fi
        fi
        sleep 1
    done
    echo "test-s10p: no aparecieron las líneas esperadas en $timeout s" >&2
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
esperar 120 || rc=$?
tr -d '\r' < "$LOG" | grep -av '^\s*$' | sed -n '/^S1 OK/,$p'
exit $rc
