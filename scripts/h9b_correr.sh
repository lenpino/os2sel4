#!/usr/bin/env bash
# One run of an image of H9b over a disk rebuilt from the template (Spec H9,
# «H9b», R3; D-332, 8). Called by scripts/test-h9b.sh and
# scripts/test-h9bn.sh, which give the image, the configuration, the pattern
# of the last line and the checks of the manifest.
#
# Usage: scripts/h9b_correr.sh IMAGEN CONFIG
#   IMAGEN  h9b (B only) or h9bn (A and B)
#   CONFIG  A: QEMU (scripts/run-qemu.sh --imagen IMAGEN --qmp --disco), the
#           image as master of the primary IDE channel; B: VMware Fusion,
#           nogui, with the disk in ide0:0 over the raw image (VMDK
#           monolithicFlat, as in H9 R1 and H9a R3).
#
# The disk image is rebuilt from test/fixtures/h9/plantilla/
# (scripts/h9a_plantilla.py reconstruir, which checks its SHA-256) in
# out/discos-h9b/ at the start of every run. After the run the image must
# have the SHA-256 of the template: H9b is read-only (D-332, 8). The run is
# kept in out/corridas/IMAGEN/<date and time>-CONFIG/: COM2 (serial.log), COM1
# (com1.log), the manifest (manifiesto.txt), the checks (resumen.txt), the
# SHA-256 of the images and the commit. Exits with 0 if the run ended, the
# disk did not change and every check passed.

set -euo pipefail
source "$(dirname "$0")/common.sh"

IMAGEN=${1:-}
CONFIG=${2:-}
case "$IMAGEN/$CONFIG" in
    h9b/B|h9bn/A|h9bn/B) ;;
    *) die "uso: scripts/h9b_correr.sh h9b B | h9bn A|B" ;;
esac
in_container && die "h9b_correr.sh corre en macOS"
IMG="$ROOT/out/$CONFIG-$IMAGEN"
[ -f "$IMG/kernel.elf32" ] || die "falta out/$CONFIG-$IMAGEN; ejecute scripts/build.sh $CONFIG $IMAGEN"
PLANTILLA="$ROOT/test/fixtures/h9/plantilla"
DISCOS="$ROOT/out/discos-h9b"
mkdir -p "$DISCOS"
DISCO="$DISCOS/$IMAGEN-$CONFIG.img"
CORRIDA="$ROOT/out/corridas/$IMAGEN/$(date +%Y-%m-%dT%H%M%S)-$CONFIG"
mkdir -p "$CORRIDA"
LOG="$IMG/serial.log"
COM1_LOG="$IMG/com1.log"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
VMX="$IMG/vm/os2sel4.vmx"
ESPERADO=$(cut -d' ' -f1 "$PLANTILLA/sha256.txt")

if [ "$IMAGEN" = h9b ]; then
    FIN_LOG="$COM1_LOG"
    FIN='^H9B fin lineas='
else
    FIN_LOG="$LOG"
    FIN='^H9BN (OK|FALLA)'
fi

sha() {
    local evento=$1 archivo=$2
    echo "$(date +%Y-%m-%dT%H:%M:%S) $evento $(shasum -a 256 "$archivo" | cut -d' ' -f1) ${archivo#"$ROOT"/}" \
        >> "$CORRIDA/sha256-imagenes.txt"
}

esperar_fin() {
    local limite=$1 start=$SECONDS
    while [ $((SECONDS - start)) -lt "$limite" ]; do
        # Without a pipe into grep -q (BUG-015): COM1 lines end in CR LF, and «^» still matches.
        log_contiene "$FIN" "$FIN_LOG" && return 0
        sleep 1
    done
    return 1
}

python3 -I "$ROOT/scripts/h9a_plantilla.py" reconstruir "$PLANTILLA" "$DISCO" > "$CORRIDA/reconstruccion.txt"
sha antes "$DISCO"

RC=0
rm -f "$LOG" "$COM1_LOG"
if [ "$CONFIG" = A ]; then
    "${QEMU_X86:-$(brew --prefix qemu)/bin/qemu-system-x86_64}" --version | head -1 > "$CORRIDA/maquina.txt"
    qmp="$IMG/qmp.sock"
    "$ROOT/scripts/run-qemu.sh" --imagen "$IMAGEN" --qmp "$qmp" --disco "$DISCO" > "$CORRIDA/run-qemu.txt" 2>&1 &
    qpid=$!
    sleep 1
    esperar_fin 180 || { echo "$IMAGEN: la corrida no terminó en 180 s"; RC=1; }
    sleep 1
    python3 - "$qmp" <<'PY'
import json, socket, sys, time
s = socket.socket(socket.AF_UNIX)
s.connect(sys.argv[1])
s.recv(4096)
for orden in ("qmp_capabilities", "quit"):
    s.sendall(json.dumps({"execute": orden}).encode() + b"\n")
    time.sleep(0.3)
PY
    wait "$qpid" || RC=1
else
    [ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
    if "$VMRUN" -T fusion list | grep -qF "$VMX"; then
        "$VMRUN" -T fusion stop "$VMX" hard
    fi
    rm -rf "$IMG/vm"
    mkdir -p "$IMG/vm"
    python3 -I "$ROOT/scripts/h9_imagen.py" vmdk "$DISCO" "$DISCOS/$IMAGEN-B.vmdk" > /dev/null
    sed -e "s|@ISO@|$IMG/os2sel4.iso|" -e "s|@SERIAL_LOG@|$LOG|" -e "s|@COM1_LOG@|$COM1_LOG|" \
        "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$VMX"
    cat >> "$VMX" <<VMX

# Spec H9, «H9b», R3: raw disk image on the primary IDE channel, for this run only.
ide0:0.present = "TRUE"
ide0:0.deviceType = "disk"
ide0:0.fileName = "$DISCOS/$IMAGEN-B.vmdk"
ide0:0.startConnected = "TRUE"
VMX
    cp "$VMX" "$CORRIDA/os2sel4.vmx"
    echo "$("$VMRUN" | grep -m1 'vmrun version' || true)" > "$CORRIDA/maquina.txt"
    trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true' EXIT
    "$VMRUN" -T fusion start "$VMX" nogui
    touch "$LOG" "$COM1_LOG"
    esperar_fin 300 || { echo "$IMAGEN: la corrida no terminó en 300 s"; RC=1; }
    sleep 3
    "$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true
    trap - EXIT
    # The image is read only after vmware-vmx has released the disk.
    for _ in $(seq 1 30); do
        "$VMRUN" -T fusion list | grep -qF "$VMX" || break
        sleep 1
    done
fi
tr -d '\r' < "$LOG" > "$CORRIDA/serial.log"
tr -d '\r' < "$COM1_LOG" > "$CORRIDA/com1.log"
sha despues "$DISCO"

RESUMEN="$CORRIDA/resumen.txt"
{
    echo "== $IMAGEN en $CONFIG"
    obtenido=$(shasum -a 256 "$DISCO" | cut -d' ' -f1)
    if [ "$obtenido" = "$ESPERADO" ]; then
        echo "ok     la imagen del disco no cambió (SHA-256 de la plantilla, $ESPERADO)"
    else
        echo "FALLA  la imagen del disco cambió: $obtenido, se esperaba $ESPERADO"
    fi
    if grep -aq '^files: disco montado volumen=disk' "$CORRIDA/serial.log"; then
        echo "ok     $(grep -a -m1 '^files: disco montado' "$CORRIDA/serial.log")"
    else
        echo "FALLA  files no montó disk: $(grep -a -m1 '^files: disco' "$CORRIDA/serial.log" || echo 'sin línea')"
    fi
    if grep -aqE 'estado no declarado|^files: disco falla' "$CORRIDA/serial.log"; then
        echo "FALLA  $(grep -aE -m1 'estado no declarado|^files: disco falla' "$CORRIDA/serial.log")"
    else
        echo "ok     ningún estado no declarado ni falla del dispositivo en COM2"
    fi
    if [ "$IMAGEN" = h9b ]; then
        grep -a '^H9B ' "$CORRIDA/com1.log" > "$CORRIDA/manifiesto.txt" || true
        python3 -I "$ROOT/scripts/h9b_contrastar.py" os2 "$CORRIDA/com1.log" || echo "rc=1"
    else
        grep -a '^H9BN ' "$CORRIDA/serial.log" > "$CORRIDA/manifiesto.txt" || true
        if grep -aq "^H9BN OK $CONFIG" "$CORRIDA/serial.log"; then
            echo "ok     H9BN OK $CONFIG"
        else
            echo "FALLA  falta «H9BN OK ${CONFIG}»: $(grep -a -m1 '^H9BN FALLA' "$CORRIDA/serial.log" || echo 'sin línea')"
        fi
        python3 -I "$ROOT/scripts/h9b_contrastar.py" nativo "$CORRIDA/serial.log" || echo "rc=1"
        python3 -I "$ROOT/scripts/h9b_contrastar.py" medidas "$CORRIDA/serial.log" || echo "rc=1"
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
    $([ "$CONFIG" = B ] && echo "out/$CONFIG-$IMAGEN/os2sel4.iso"); do shasum -a 256 "$f"; done) > "$CORRIDA/sha256.txt"
echo "rc=$RC" > "$CORRIDA/rc.txt"
echo "$IMAGEN: corrida guardada en ${CORRIDA#"$ROOT"/} (rc=$RC)"
exit "$RC"
