#!/usr/bin/env bash
# Runs the integrated test of H9a (test/h9a/) twice on the same disk image,
# in A or B, and checks the image from the host after every boot (Spec H9,
# «H9a», «Prueba integrada»; D-331, 4, and its precisions of 11 December
# 2026).
#
# Usage: scripts/test-h9a.sh A|B
#   A  QEMU (scripts/run-qemu.sh --imagen h9a --qmp --disco): the image is
#      the master of the primary IDE channel. When files prints «H9A fin» or
#      «H9A detenida» the script sends QMP «quit».
#   B  VMware Fusion, nogui, with a copy of the .vmx of the run plus a disk
#      in ide0:0 over the raw image (VMDK descriptor of type
#      monolithicFlat, as in H9 R1); the CD stays in ide1:0. No VNC. When
#      files prints its last line the script powers the VM off.
#
# The image is rebuilt from the template (test/fixtures/h9/plantilla/,
# scripts/h9a_plantilla.py reconstruir, which checks its SHA-256) at the
# start of every run, in out/discos-h9a/. After each boot, scripts/h9a.py
# checks separately: (a) track 0 identical to the template; (b) no sector
# outside the authorized ones changed; the pattern of the run identifier in
# the authorized sectors; and, after the second boot, (c) the image
# identical to the image after the first one. scripts/h9a.py serial checks
# the COM2 of each boot. The SHA-256 of the images go to
# out/discos-h9a/sha256.log and to the run directory,
# out/corridas/h9a/<date and time>-<config>/. out/<config>-h9a/serial.log is
# left with the COM2 of the second boot. Exits with 0 if both boots and
# every check passed.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = A ] || [ "$CONFIG" = B ] || die "uso: scripts/test-h9a.sh A|B"
in_container && die "test-h9a.sh corre en macOS"
IMG="$ROOT/out/$CONFIG-h9a"
[ -f "$IMG/kernel.elf32" ] || die "falta out/$CONFIG-h9a; ejecute scripts/build.sh $CONFIG h9a"
PLANTILLA="$ROOT/test/fixtures/h9/plantilla"
DISCOS="$ROOT/out/discos-h9a"
mkdir -p "$DISCOS"
BASE="$DISCOS/plantilla.img"
DISCO="$DISCOS/$CONFIG.img"
TRAS1="$DISCOS/$CONFIG-tras1.img"
CORRIDA="$ROOT/out/corridas/h9a/$(date +%Y-%m-%dT%H%M%S)-$CONFIG"
mkdir -p "$CORRIDA"
LOG="$IMG/serial.log"
COM1_LOG="$IMG/com1.log"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
VMX="$IMG/vm/os2sel4.vmx"

sha() {
    local evento=$1 archivo=$2 linea
    linea="$(date +%Y-%m-%dT%H:%M:%S) $evento $(shasum -a 256 "$archivo" | cut -d' ' -f1) ${archivo#"$ROOT"/}"
    echo "$linea" >> "$DISCOS/sha256.log"
    echo "$linea" >> "$CORRIDA/sha256-imagenes.txt"
}

esperar_fin() {
    local limite=$1 start=$SECONDS
    while [ $((SECONDS - start)) -lt "$limite" ]; do
        log_contiene '^H9A (fin|detenida)' "$LOG" && return 0
        sleep 1
    done
    return 1
}

python3 -I "$ROOT/scripts/h9a_plantilla.py" reconstruir "$PLANTILLA" "$BASE" > "$CORRIDA/reconstruccion.txt"
sha plantilla "$BASE"
rm -f "$DISCO" "$TRAS1"
cp "$BASE" "$DISCO"
sha antes "$DISCO"

if [ "$CONFIG" = B ]; then
    [ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
    if "$VMRUN" -T fusion list | grep -qF "$VMX"; then
        "$VMRUN" -T fusion stop "$VMX" hard
    fi
    rm -rf "$IMG/vm"
    mkdir -p "$IMG/vm"
    python3 -I "$ROOT/scripts/h9_imagen.py" vmdk "$DISCO" "$DISCOS/B.vmdk" > /dev/null
    cp "$DISCOS/B.vmdk" "$CORRIDA/B.vmdk"
    sed -e "s|@ISO@|$IMG/os2sel4.iso|" -e "s|@SERIAL_LOG@|$LOG|" -e "s|@COM1_LOG@|$COM1_LOG|" \
        "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$VMX"
    cat >> "$VMX" <<VMX

# Spec H9, «H9a», R3: raw disk image on the primary IDE channel, for this run only.
ide0:0.present = "TRUE"
ide0:0.deviceType = "disk"
ide0:0.fileName = "$DISCOS/B.vmdk"
ide0:0.startConnected = "TRUE"
VMX
    cp "$VMX" "$CORRIDA/os2sel4.vmx"
    # vmrun without arguments prints its version and exits with an error.
    echo "$("$VMRUN" | grep -m1 'vmrun version' || true)" > "$CORRIDA/maquina.txt"
else
    "${QEMU_X86:-$(brew --prefix qemu)/bin/qemu-system-x86_64}" --version | head -1 > "$CORRIDA/maquina.txt"
fi

# One boot of the image over $DISCO; returns 1 if files did not end in time.
arrancar() {
    local rc=0
    rm -f "$LOG" "$COM1_LOG"
    if [ "$CONFIG" = A ]; then
        local qmp="$IMG/qmp.sock" qpid
        "$ROOT/scripts/run-qemu.sh" --imagen h9a --qmp "$qmp" --disco "$DISCO" > "$CORRIDA/run-qemu-$1.txt" 2>&1 &
        qpid=$!
        sleep 1
        esperar_fin 120 || { echo "test-h9a: el arranque $1 no terminó en 120 s"; rc=1; }
        python3 - "$qmp" <<'PY'
import json, socket, sys, time
s = socket.socket(socket.AF_UNIX)
s.connect(sys.argv[1])
s.recv(4096)
for orden in ("qmp_capabilities", "quit"):
    s.sendall(json.dumps({"execute": orden}).encode() + b"\n")
    time.sleep(0.3)
PY
        wait "$qpid" || rc=1
    else
        trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true' EXIT
        "$VMRUN" -T fusion start "$VMX" nogui
        touch "$LOG" "$COM1_LOG"
        esperar_fin 180 || { echo "test-h9a: el arranque $1 no terminó en 180 s"; rc=1; }
        sleep 2
        "$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true
        trap - EXIT
        # The image is read only after vmware-vmx has released the disk.
        for _ in $(seq 1 30); do
            "$VMRUN" -T fusion list | grep -qF "$VMX" || break
            sleep 1
        done
    fi
    tr -d '\r' < "$LOG" > "$CORRIDA/serial-$1.log"
    cp "$COM1_LOG" "$CORRIDA/com1-$1.log"
    return $rc
}

RC=0
ID=""
for N in 1 2; do
    echo "== arranque $N"
    arrancar "$N" || RC=1
    sha "despues-$N" "$DISCO"
    RESUMEN="$CORRIDA/resumen-$N.txt"
    {
        echo "== COM2 del arranque $N (scripts/h9a.py serial)"
        python3 -I "$ROOT/scripts/h9a.py" serial "$CORRIDA/serial-$N.log" "$N" || echo "rc=1"
    } > "$RESUMEN"
    log_contiene '^rc=1$' "$RESUMEN" && RC=1
    # The identifier of the first boot is the one both boots must show. An
    # empty identifier in either boot is a failure, and the image verifier
    # always gets --id, so the pattern check is never skipped (BUG-018).
    ID_N=$(sed -n 's/^id=//p' "$RESUMEN")
    if [ -z "$ID_N" ]; then
        echo "FALLA  el arranque $N no muestra el identificador de la corrida" >> "$RESUMEN"
        RC=1
    fi
    if [ "$N" = 1 ]; then
        ID=$ID_N
    elif [ "$ID_N" != "$ID" ]; then
        echo "FALLA  el arranque 2 muestra el id «$ID_N», no el del arranque 1 («$ID»)" >> "$RESUMEN"
        RC=1
    fi
    ARGS=(--id "$ID")
    [ "$N" = 2 ] && ARGS+=(--igual "$TRAS1")
    {
        echo "== imagen tras el arranque $N (scripts/h9a.py imagen)"
        python3 -I "$ROOT/scripts/h9a.py" imagen "$PLANTILLA" "$DISCO" ${ARGS[@]+"${ARGS[@]}"} || echo "rc=1"
    } >> "$RESUMEN"
    log_contiene '^rc=1$' "$RESUMEN" && RC=1
    cat "$RESUMEN"
    [ "$N" = 1 ] && cp "$DISCO" "$TRAS1"
done

{
    echo "commit $(git -C "$ROOT" rev-parse HEAD)"
    echo "cambios sin commit:"
    git -C "$ROOT" status --short
} > "$CORRIDA/commit.txt"
(cd "$ROOT" && for f in "out/$CONFIG-h9a/kernel.elf32" "out/$CONFIG-h9a/roottask.elf" \
    $([ "$CONFIG" = B ] && echo "out/$CONFIG-h9a/os2sel4.iso"); do shasum -a 256 "$f"; done) > "$CORRIDA/sha256.txt"
echo "rc=$RC" > "$CORRIDA/rc.txt"
echo "test-h9a: corrida guardada en ${CORRIDA#"$ROOT"/} (rc=$RC)"
exit "$RC"
