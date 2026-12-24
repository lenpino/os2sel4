#!/usr/bin/env bash
# Runner of the line input images of H10c (Spec H10, H10c; D-347, 9): h10c
# (H10C.EXE, H10LEE.EXE and H10SH.EXE; B only) and h10cn (the native reader
# h10cnc; A and B), and h10dn (Spec H10, H10d, d2, part 1c: the break key
# and interrupt on the native client h10dnc; A and B), and h10de (Spec H10,
# H10d, d2, part 2 e and f: the stop points and H10DE.EXE; B only), and
# h10ds (Spec H10, H10d, d3: the contrast with ArcaOS; B only, keys and
# checks from scripts/h10ds.py). The keys come from scripts/h10c.py: by QMP send-key in A
# and by the VNC of the VM in B, which listens on 127.0.0.1 only (checked
# before any key is sent). Leaves the run in out/corridas/<image>/.
#
# Usage: scripts/h10c_correr.sh h10c|h10de|h10ds B | h10cn|h10dn A|B
# Requires the image of scripts/build.sh <config> <image>.

set -euo pipefail
source "$(dirname "$0")/common.sh"

IMAGEN=${1:-}
CONFIG=${2:-}
case "$IMAGEN:$CONFIG" in h10c:B|h10de:B|h10ds:B|h10cn:A|h10cn:B|h10dn:A|h10dn:B) ;; *) die "uso: scripts/h10c_correr.sh h10c|h10de|h10ds B | h10cn|h10dn A|B" ;; esac
in_container && die "h10c_correr.sh corre en macOS"
IMG="$ROOT/out/$CONFIG-$IMAGEN"
[ -f "$IMG/kernel.elf32" ] || die "falta out/$CONFIG-$IMAGEN; ejecute scripts/build.sh $CONFIG $IMAGEN"
CORRIDA="$ROOT/out/corridas/$IMAGEN/$(date +%Y-%m-%dT%H%M%S)-$CONFIG"
mkdir -p "$CORRIDA"
LOG="$IMG/serial.log"
COM1_LOG="$IMG/com1.log"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
VMX="$IMG/vm/os2sel4.vmx"
PORT=5972
if [ "$IMAGEN" = h10c ]; then
    MARCAS=$COM1_LOG              # H10C.EXE writes on handle 1, the console on COM1
    FIN='^S0 H10C\.fin ok=1'      # on COM1
    INICIO='^os2: exec H10C\.EXE '  # on COM2
elif [ "$IMAGEN" = h10de ]; then
    MARCAS=$COM1_LOG              # H10DE.EXE writes on handle 1, the console on COM1
    FIN='^S0 H10DE\.fin ok=1'
    INICIO='^os2: exec H10DE\.EXE '
elif [ "$IMAGEN" = h10ds ]; then
    MARCAS=$COM1_LOG              # the probes and H10SH.EXE write on the console, COM1
    FIN='^S0 H10DS\.fin ok=1'
    INICIO='^os2: exec H10DS\.EXE '
elif [ "$IMAGEN" = h10cn ]; then
    MARCAS=$LOG                   # h10cnc writes on COM2
    FIN='^H10CN (OK|FALLA)'       # on COM2
    INICIO='^H10CN inicio'
else
    MARCAS=$LOG                   # h10dnc and h10dnper write on COM2
    FIN='^H10DN (OK|FALLA)'
    INICIO='^H10DN inicio'
fi

# esperar REGEX SECONDS [FILE]: FILE is COM2 by default.
esperar() {
    local patron=$1 limite=$2 archivo=${3:-$LOG} start=$SECONDS
    while [ $((SECONDS - start)) -lt "$limite" ]; do
        log_contiene "$patron" "$archivo" && return 0
        sleep 1
    done
    return 1
}

rm -f "$LOG" "$COM1_LOG"
RC=0
if [ "$CONFIG" = A ]; then
    "${QEMU_X86:-$(brew --prefix qemu)/bin/qemu-system-x86_64}" --version | head -1 > "$CORRIDA/maquina.txt"
    QMP="$IMG/qmp.sock"
    "$ROOT/scripts/run-qemu.sh" --imagen "$IMAGEN" --qmp "$QMP" > "$CORRIDA/run-qemu.txt" 2>&1 &
    QPID=$!
    sleep 1
    esperar "$INICIO" 120 || { echo "$IMAGEN: no llegó «${INICIO}» en 120 s"; RC=1; }
    python3 -I "$ROOT/scripts/h10c.py" teclas "$IMAGEN" qmp "$QMP" "$MARCAS" "$CORRIDA" || RC=1
    esperar "$FIN" 120 "$MARCAS" || { echo "$IMAGEN: no llegó «${FIN}» en 120 s"; RC=1; }
    sleep 1
    python3 - "$QMP" <<'PY'
import json, socket, sys, time
s = socket.socket(socket.AF_UNIX)
s.connect(sys.argv[1])
s.recv(4096)
for orden in ("qmp_capabilities", "quit"):
    s.sendall(json.dumps({"execute": orden}).encode() + b"\n")
    time.sleep(0.3)
PY
    wait "$QPID" || RC=1
else
    [ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
    if "$VMRUN" -T fusion list | grep -qF "$VMX"; then
        "$VMRUN" -T fusion stop "$VMX" hard
    fi
    rm -rf "$IMG/vm"
    mkdir -p "$IMG/vm"
    sed -e "s|@ISO@|$IMG/os2sel4.iso|" -e "s|@SERIAL_LOG@|$LOG|" -e "s|@COM1_LOG@|$COM1_LOG|" \
        "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$VMX"
    cat >> "$VMX" <<VMX

RemoteDisplay.vnc.enabled = "TRUE"
RemoteDisplay.vnc.port = "$PORT"
RemoteDisplay.vnc.ip = "127.0.0.1"
VMX
    cp "$VMX" "$CORRIDA/os2sel4.vmx"
    echo "$("$VMRUN" | grep -m1 'vmrun version' || true)" > "$CORRIDA/maquina.txt"
    trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true' EXIT
    "$VMRUN" -T fusion start "$VMX" nogui
    touch "$LOG" "$COM1_LOG"
    if esperar "$INICIO" 180; then
        sleep 2
        if vnc_solo_local "$PORT" > "$CORRIDA/vnc-escucha.txt"; then
            if [ "$IMAGEN" = h10ds ]; then
                python3 -I "$ROOT/scripts/h10ds.py" teclas vnc "$PORT" "$MARCAS" "$CORRIDA" || RC=1
            else
                python3 -I "$ROOT/scripts/h10c.py" teclas "$IMAGEN" vnc "$PORT" "$MARCAS" "$CORRIDA" || RC=1
            fi
        else
            echo "$IMAGEN: el VNC de la VM no escucha solo en 127.0.0.1:$PORT; no envío teclas"
            RC=1
        fi
        cat "$CORRIDA/vnc-escucha.txt"
        esperar "$FIN" 180 "$MARCAS" || { echo "$IMAGEN: no llegó «${FIN}» en 180 s"; RC=1; }
    else
        echo "$IMAGEN: no llegó «${INICIO}» en 180 s"
        RC=1
    fi
    sleep 3
    "$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true
    trap - EXIT
fi
tr -d '\r' < "$LOG" > "$CORRIDA/serial.log"
cp "$COM1_LOG" "$CORRIDA/com1.log"

RESUMEN="$CORRIDA/resumen.txt"
{
    echo "== $IMAGEN en $CONFIG"
    for p in 'estado no declarado' 'sin respuesta válida' 'banco de lecturas lleno' 'banco de esperas de teclado lleno'; do
        if grep -aq "$p" "$CORRIDA/serial.log"; then
            echo "FALLA  $(grep -a -m1 "$p" "$CORRIDA/serial.log")"
        else
            echo "ok     ninguna línea «${p}» en COM2"
        fi
    done
    if [ "$IMAGEN" = h10c ]; then
        python3 -I "$ROOT/scripts/h10c.py" comprobar h10c "$CORRIDA/com1.log" "$CORRIDA" || echo "rc=1"
    elif [ "$IMAGEN" = h10ds ]; then
        python3 -I "$ROOT/scripts/h10ds.py" comprobar "$CORRIDA/com1.log" "$CORRIDA/serial.log" \
            "$ROOT/out/build-B-h10ds/test/h10ds/cpio" "$CORRIDA" || echo "rc=1"
    else
        python3 -I "$ROOT/scripts/h10c.py" comprobar "$IMAGEN" "$CORRIDA/com1.log" "$CORRIDA/serial.log" "$CORRIDA" \
            || echo "rc=1"
    fi
} > "$RESUMEN"
grep -aqE '^(FALLA|rc=1)' "$RESUMEN" && RC=1
cat "$RESUMEN"
{
    echo "commit $(git -C "$ROOT" rev-parse HEAD)"
    echo "cambios sin commit:"
    git -C "$ROOT" status --short
} > "$CORRIDA/commit.txt"
(cd "$ROOT" && for f in "out/$CONFIG-$IMAGEN/kernel.elf32" "out/$CONFIG-$IMAGEN/roottask.elf" \
        out/s0/h10c/H10C.EXE out/s0/h10de/H10DE.EXE out/s0/h10/H10LEE.EXE out/guest/H10SH.EXE \
        out/s0/h10ds/H10DS.EXE out/s0/h10pc/H10SIG2.EXE out/s0/h10pc2/H10SIG3.EXE out/s0/h10/H10KID.EXE; do
    [ -f "$f" ] && shasum -a 256 "$f"; done) > "$CORRIDA/sha256.txt"
echo "rc=$RC" > "$CORRIDA/rc.txt"
echo "$IMAGEN: corrida guardada en ${CORRIDA#"$ROOT"/} (rc=$RC)"
exit "$RC"
