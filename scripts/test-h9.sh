#!/usr/bin/env bash
# Runs the ATA probe of Spec H9, R1 (test/h9/) in A or B with its own disk
# image, and checks the image from the host after the machine is off.
#
# Usage: scripts/test-h9.sh A|B
#   A  QEMU (scripts/run-qemu.sh --imagen h9 --qmp --disco): the image is
#      the master of the primary IDE channel. When the probe prints «H9 fin»
#      the script sends QMP «quit».
#   B  VMware Fusion, nogui, with a copy of the .vmx of the run plus a disk
#      in ide0:0 (primary channel) over the raw image, through a VMDK
#      descriptor of type monolithicFlat; the CD stays in ide1:0. No VNC.
#      When the probe prints «H9 fin» the script powers the VM off.
#
# Images (out/discos-h9/, review of the R1 instruction, C): base.img is the
# reference and is never attached to a machine; A.img and B.img are copies
# of it, made again before every run, one per configuration. The SHA-256 of
# every image before and after each use goes to out/discos-h9/sha256.log
# and to the run directory. Everything else of the run is kept in
# out/corridas/h9r1/<date and time>-<config>/, with the summary of
# scripts/h9r1_comprobar.py. Exits with 0 if the probe ended and the image
# check and the summary found no failure.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = A ] || [ "$CONFIG" = B ] || die "uso: scripts/test-h9.sh A|B"
in_container && die "test-h9.sh corre en macOS"
IMG="$ROOT/out/$CONFIG-h9"
[ -f "$IMG/kernel.elf32" ] || die "falta out/$CONFIG-h9; ejecute scripts/build.sh $CONFIG h9"
DISCOS="$ROOT/out/discos-h9"
mkdir -p "$DISCOS"
BASE="$DISCOS/base.img"
DISCO="$DISCOS/$CONFIG.img"
CORRIDA="$ROOT/out/corridas/h9r1/$(date +%Y-%m-%dT%H%M%S)-$CONFIG"
mkdir -p "$CORRIDA"
LOG="$IMG/serial.log"
COM1_LOG="$IMG/com1.log"
FUENTE=1
[ "$CONFIG" = A ] || FUENTE=2

sha() {
    local evento=$1 archivo=$2 linea
    linea="$(date +%Y-%m-%dT%H:%M:%S) $evento $(shasum -a 256 "$archivo" | cut -d' ' -f1) ${archivo#"$ROOT"/}"
    echo "$linea" >> "$DISCOS/sha256.log"
    echo "$linea" >> "$CORRIDA/sha256-imagenes.txt"
}

if [ ! -f "$BASE" ]; then
    python3 "$ROOT/scripts/h9_imagen.py" base "$BASE"
    sha creada "$BASE"
fi
sha antes "$BASE"
rm -f "$DISCO"
cp "$BASE" "$DISCO"
sha "antes-$CONFIG" "$DISCO"

esperar_fin() {
    local limite=$1 start=$SECONDS
    while [ $((SECONDS - start)) -lt "$limite" ]; do
        tr -d '\r' < "$LOG" 2>/dev/null | grep -aqE '^H9 (fin|detenida)' && return 0
        sleep 1
    done
    return 1
}

RC=0
if [ "$CONFIG" = A ]; then
    QMP_SOCK="$IMG/qmp.sock"
    "$ROOT/scripts/run-qemu.sh" --imagen h9 --qmp "$QMP_SOCK" --disco "$DISCO" > "$CORRIDA/run-qemu.txt" 2>&1 &
    QPID=$!
    sleep 1
    esperar_fin 120 || { echo "test-h9: la sonda no terminó en 120 s"; RC=1; }
    python3 - "$QMP_SOCK" <<'PY'
import json, socket, sys, time
s = socket.socket(socket.AF_UNIX)
s.connect(sys.argv[1])
s.recv(4096)
for orden in ("qmp_capabilities", "quit"):
    s.sendall(json.dumps({"execute": orden}).encode() + b"\n")
    time.sleep(0.3)
PY
    wait "$QPID" || RC=1
    "${QEMU_X86:-$(brew --prefix qemu)/bin/qemu-system-x86_64}" --version | head -1 > "$CORRIDA/maquina.txt"
else
    VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
    [ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
    ISO="$IMG/os2sel4.iso"
    VM_DIR="$IMG/vm"
    VMX="$VM_DIR/os2sel4.vmx"
    if "$VMRUN" -T fusion list | grep -qF "$VMX"; then
        "$VMRUN" -T fusion stop "$VMX" hard
    fi
    rm -rf "$VM_DIR"
    mkdir -p "$VM_DIR"
    rm -f "$LOG" "$COM1_LOG"
    python3 "$ROOT/scripts/h9_imagen.py" vmdk "$DISCO" "$DISCOS/B.vmdk" > /dev/null
    cp "$DISCOS/B.vmdk" "$CORRIDA/B.vmdk"
    sed -e "s|@ISO@|$ISO|" -e "s|@SERIAL_LOG@|$LOG|" -e "s|@COM1_LOG@|$COM1_LOG|" \
        "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$VMX"
    cat >> "$VMX" <<VMX

# Spec H9, R1: raw disk image on the primary IDE channel, for this run only.
ide0:0.present = "TRUE"
ide0:0.deviceType = "disk"
ide0:0.fileName = "$DISCOS/B.vmdk"
ide0:0.startConnected = "TRUE"
VMX
    cp "$VMX" "$CORRIDA/os2sel4.vmx"
    # vmrun without arguments prints its version and exits with an error.
    echo "$("$VMRUN" | grep -m1 'vmrun version' || true)" > "$CORRIDA/maquina.txt"
    trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true' EXIT
    "$VMRUN" -T fusion start "$VMX" nogui
    touch "$LOG" "$COM1_LOG"
    esperar_fin 180 || { echo "test-h9: la sonda no terminó en 180 s"; RC=1; }
    sleep 2
    "$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true
    trap - EXIT
    # The image is read only after vmware-vmx has released the disk.
    for _ in $(seq 1 30); do
        "$VMRUN" -T fusion list | grep -qF "$VMX" || break
        sleep 1
    done
fi

sha "despues-$CONFIG" "$DISCO"
tr -d '\r' < "$LOG" > "$CORRIDA/serial.log"
cp "$COM1_LOG" "$CORRIDA/com1.log"
{
    echo "commit $(git -C "$ROOT" rev-parse HEAD)"
    echo "cambios sin commit:"
    git -C "$ROOT" status --short
} > "$CORRIDA/commit.txt"
(cd "$ROOT" && for f in "out/$CONFIG-h9/kernel.elf32" "out/$CONFIG-h9/roottask.elf" \
    $([ "$CONFIG" = B ] && echo "out/$CONFIG-h9/os2sel4.iso"); do shasum -a 256 "$f"; done) > "$CORRIDA/sha256.txt"
RESUMEN="$CORRIDA/resumen.txt"
echo "== imagen después de apagar (scripts/h9_imagen.py comprobar)" > "$RESUMEN"
python3 "$ROOT/scripts/h9_imagen.py" comprobar "$DISCO" "$BASE" "$FUENTE" >> "$RESUMEN" || RC=1
python3 -I "$ROOT/scripts/h9r1_comprobar.py" "$CORRIDA/serial.log" >> "$RESUMEN" || RC=1
echo "rc=$RC" >> "$RESUMEN"
cat "$RESUMEN"
echo "test-h9: corrida guardada en ${CORRIDA#"$ROOT"/}"
exit "$RC"
