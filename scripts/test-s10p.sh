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
# ready, cases 1 to 11 of s10ptest (case 3 with «S10P bloque tid=<t> sin
# cambios» for both threads: invariant of D-205, 4) and «S10P OK B»; if every
# «monitor: paginación tid=<t> cr0=<x> cr3=<x> cr4=<x>» line has CR0.PG and
# CR4.PSE set and CR3 equal to the per-thread block of its tid (0xF4000000 +
# tid × 0x4000), one line per thread that enters the guest (seventeen:
# cases 1, 2, 4 and 5, both threads of cases 3, 10 and 11, the five runs of
# case 7 and the probes of cases 8 and 9; the thread of case 6 has no block); if the
# five «S10P medida» lines of case 7 are there; if case 10 logged «S10P
# épocas» (with at least 50 forced windows, checked by s10ptest) and memory
# handed frames of its process to the other one and (E) kept frames
# («memoria: prueba de épocas pid=<p> ... entregados=<n> retenciones=<r>»,
# n > 0 and r > 0); if COM1 holds «S10P paginacion», «S10P cruce» and «S10P
# remapeo» (case 11: read through the host window after the remapping); and if no line
# starts with «S10P FALLA», «memoria: » (other than the budgets line, Spec S10,
# and the epoch probe of case 10), «objetos: », «consola: » nor «srvloop: »,
# nor is a «monitor: » line other than those, the unknown VMCALL that case 1
# causes on purpose, the rejected block of case 6 and the late faults of
# DosQueryHType in case 10 (X freed between the check and the write).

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
S10P caso 8 OK
S10P caso 9 OK
S10P caso 10 OK
S10P caso 11 OK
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
if vistas != 17 or mal:
    print(f"test-s10p: líneas de paginación incorrectas ({vistas}): {mal}")
    sys.exit(1)
PY
}

# Cases 8 and 9 (R5b): the probe of the monitor logs the address it writes
# and the ip of its store; the VM fault that the personality reports must have
# that ip and that address, the first G (KAL42_EPOCH_GLOBAL) and the second
# its address in the host window. Then «S10P reposo tras las sondas».
sondas_ok() {
    python3 - "$1" <<'PY'
import re, sys
lineas = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "").split("\n")
sonda = re.compile(r"^monitor: prueba de épocas tid=1 g=(\d+) dir=0x([0-9a-f]+) ip=0x([0-9a-f]+)$")
fallo = re.compile(r"^S10P fallo del monitor tipo=(\d+) ip=0x([0-9a-f]+) dir=0x([0-9a-f]+)$")
s = [sonda.match(l) for l in lineas if l.startswith("monitor: prueba de épocas")]
f = [fallo.match(l) for l in lineas if l.startswith("S10P fallo del monitor")]
esperadas = [0x1100040000, 0x1000000000 + 0x1100040000]
if len(s) != 2 or len(f) != 2 or not all(s) or not all(f):
    print(f"test-s10p: sondas de épocas incompletas: {len(s)} sondas, {len(f)} fallos")
    sys.exit(1)
for ms, mf, dir_esperada in zip(s, f, esperadas):
    g, d, ip = int(ms.group(1)), int(ms.group(2), 16), int(ms.group(3), 16)
    fip, fdir = int(mf.group(2), 16), int(mf.group(3), 16)
    if g < 1 or d != dir_esperada or fdir != d or fip != ip:
        print(f"test-s10p: sonda g={g} dir={d:#x} ip={ip:#x}, fallo dir={fdir:#x} ip={fip:#x}")
        sys.exit(1)
if "S10P reposo tras las sondas" not in lineas:
    print("test-s10p: falta «S10P reposo tras las sondas»")
    sys.exit(1)
PY
}

# Case 10 (R5b): «S10P épocas» with writes, retained and reclaimed frames,
# and the line of memory for that pid with frames handed to process C.
epocas_ok() {
    python3 - "$1" <<'PY'
import re, sys
lineas = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "").split("\n")
pat = re.compile(r"^S10P épocas pid=(\d+) iteraciones=(\d+) escrituras=(\d+) rechazadas=(\d+) "
                 r"retenidos=(\d+) recuperados=(\d+) ventanas=(\d+)$")
e = [(i, m) for i, m in enumerate(map(pat.match, lineas)) if m]
if len(e) != 1:
    print(f"test-s10p: {len(e)} líneas «S10P épocas»")
    sys.exit(1)
i, e = e[0][0], [e[0][1]]
pid = e[0].group(1)
# Memory logs it when the process ends, after «S10P épocas» (PIDs are reused).
mem = re.compile(rf"^memoria: prueba de épocas pid={pid} recuperados=(\d+) entregados=(\d+) retenciones=(\d+)$")
m = [x for x in map(mem.match, lineas[i:]) if x]
if len(m) != 1 or int(m[0].group(2)) == 0:
    print(f"test-s10p: memoria no entregó frames de X al otro proceso: {[x.group(0) for x in m]}")
    sys.exit(1)
if int(m[0].group(3)) == 0:
    print(f"test-s10p: (E) no retuvo ningún frame: {m[0].group(0)}")
    sys.exit(1)
print(f"test-s10p: {e[0].group(0)}; {m[0].group(0)}")
PY
}

completo() {
    [ "$(marcadores "$1")" = "$ESPERADO" ]
}

# I-11 (maintenance after H10c): only complete lines, those that end in LF.
# The console and the monitor write COM2 while the test reads it, so the
# last line may still be cut: «monitor: p» of a «monitor: paginación ...»
# line is not excluded by its pattern. As in scripts/test-s10a.sh.
completas() {
    tr -d '\r' < "$1" | perl -ne 'print if /\n\z/'
}

fallo() {
    completas "$1" | sin_presupuestos | grep -av '^S10P fallo del monitor ' |
        grep -av '^memoria: prueba de épocas pid=[0-9]* recuperados=[0-9]* entregados=[0-9]* retenciones=[0-9]*$' |
        grep -aE -m1 '^(S10P FALLA|S10P fallo|memoria: |objetos: |consola: |srvloop: |S3 FALLO SERVIDOR|S3 arranque detenido|S3 FALLA)' ||
        completas "$1" | grep -a '^monitor: ' | grep -av '^monitor: paginación ' |
        grep -av '^monitor: prueba de épocas tid=1 g=' |
        grep -avx 'monitor: falla tardía dll=0x1 ordinal=0xe0' |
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
                sondas_ok "$LOG" >&2 || return 1
                epocas_ok "$LOG" >&2 || return 1
                tr -d '\r' < "$COM1_LOG" | grep -a '^S10P paginacion$' >/dev/null || { echo "test-s10p: falta «S10P paginacion» en COM1" >&2; return 1; }
                tr -d '\r' < "$COM1_LOG" | grep -a '^S10P cruce$' >/dev/null || { echo "test-s10p: falta «S10P cruce» en COM1" >&2; return 1; }
                tr -d '\r' < "$COM1_LOG" | grep -a '^S10P remapeo$' >/dev/null || { echo "test-s10p: falta «S10P remapeo» en COM1" >&2; return 1; }
                [ "$(tr -d '\r' < "$LOG" | grep -ac '^S10P medida ')" = 5 ] || { echo "test-s10p: faltan las cinco líneas «S10P medida»" >&2; return 1; }
                echo "test-s10p: «S10P OK B» con los once casos, la paginación de diecisiete hilos, las sondas, la integración de épocas y el remapeo, en $((SECONDS - start)) s"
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
