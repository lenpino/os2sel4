#!/usr/bin/env bash
# Evidence run of Spec H8, R1 (D-308, D-309, D-312): the probe image h8
# (test/h8/) in A or B. macOS only.
#
# Usage: scripts/test-h8.sh A | B
#   A   QEMU through scripts/run-qemu.sh --imagen h8 --qmp, driven by
#       scripts/h8r1_qemu.py: guest memory 0xB8000 and screen dumps before
#       and after the pattern, the BIOS data area and the MADT read by QMP,
#       the keys of the list injected with send-key, and the cursor
#       registers read from the monitor.
#   B   VMware Fusion with its window (gui) and the VNC server of the VM on
#       port 5971 of 127.0.0.1 only (RemoteDisplay.vnc with .ip =
#       127.0.0.1, added to a copy of the .vmx only for this run; the run
#       fails if the port listens elsewhere). It tries the VNC path
#       (scripts/h8_vnc.py: info, screen capture and keys) and «vmrun
#       captureScreen»; if a step does not work, it is recorded and the key
#       is pressed by hand in the window.
#       After the automatic keys it waits for the manual ones until the
#       file out/B-h8/fin exists (or 900 s) and powers the VM off.
#
# Requires the image of scripts/build.sh A h8 or B h8. Keeps everything in
# out/corridas/h8r1/<date and time>-<config>/ with the commit and the
# SHA-256 of the binaries, and prints the summary of
# scripts/h8r1_comprobar.py. Exits with 0 if the run ended and the checker
# found the COM2 evidence complete.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
check_config "$CONFIG"
in_container && die "test-h8.sh corre en macOS"
IMG="$ROOT/out/$CONFIG-h8"
LOG="$IMG/serial.log"
COM1_LOG="$IMG/com1.log"
CORRIDA="$ROOT/out/corridas/h8r1/$(date +%Y-%m-%dT%H%M%S)-$CONFIG"
mkdir -p "$CORRIDA"

# Waits for an extended regex in COM2. Usage: esperar_linea REGEX SECONDS
esperar_linea() {
    local start=$SECONDS
    while [ $((SECONDS - start)) -lt "$2" ]; do
        tr -d '\r' < "$LOG" 2>/dev/null | grep -aqE "$1" && return 0
        sleep 1
    done
    return 1
}

if [ "$CONFIG" = A ]; then
    [ -f "$IMG/roottask.elf" ] || die "falta out/A-h8; ejecute scripts/build.sh A h8"
    SOCK="$IMG/qmp.sock"
    "$ROOT/scripts/run-qemu.sh" --imagen h8 --qmp "$SOCK" > "$CORRIDA/run-qemu.txt" 2>&1 &
    RUN_PID=$!
    trap 'kill "$RUN_PID" 2>/dev/null || true' EXIT
    rc=0
    python3 "$ROOT/scripts/h8r1_qemu.py" "$SOCK" "$LOG" "$CORRIDA" || rc=1
    wait "$RUN_PID" || rc=1
    trap - EXIT
    BINARIOS="out/A-h8/kernel.elf32 out/A-h8/roottask.elf"
else
    VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
    [ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
    ISO="$IMG/os2sel4.iso"
    [ -f "$ISO" ] || die "falta out/B-h8/os2sel4.iso; ejecute scripts/build.sh B h8"
    VM_DIR="$IMG/vm"
    VMX="$VM_DIR/os2sel4.vmx"
    PORT=5971
    if "$VMRUN" -T fusion list | grep -qF "$VMX"; then
        "$VMRUN" -T fusion stop "$VMX" hard
    fi
    rm -rf "$VM_DIR" "$IMG/fin"
    mkdir -p "$VM_DIR"
    rm -f "$LOG" "$COM1_LOG"
    sed -e "s|@ISO@|$ISO|" -e "s|@SERIAL_LOG@|$LOG|" -e "s|@COM1_LOG@|$COM1_LOG|" \
        "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$VMX"
    cat >> "$VMX" <<VMX

# Spec H8, R1 (item 4): VNC server of the VM, for this run only, on
# 127.0.0.1 only (decision 4 of the review of R5 of H8).
RemoteDisplay.vnc.enabled = "TRUE"
RemoteDisplay.vnc.port = "$PORT"
RemoteDisplay.vnc.ip = "127.0.0.1"
VMX
    echo "Fusion: $("$VMRUN" | grep -m1 'vmrun version')"
    trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true' EXIT
    "$VMRUN" -T fusion start "$VMX" gui
    touch "$LOG" "$COM1_LOG"
    VNC="$CORRIDA/vnc.txt"
    : > "$VNC"
    vnc() { echo "\$ h8_vnc.py $*" >> "$VNC"; python3 "$ROOT/scripts/h8_vnc.py" 127.0.0.1 "$PORT" "$@" >> "$VNC" 2>&1; }

    esperar_linea '^H8 pausa:' 120 || die "la sonda no llegó a la pausa (ver $LOG)"
    sleep 2
    # Decision 4 of the review of R5: only 127.0.0.1, or the VM is powered
    # off (the trap) and the run fails before any key is sent.
    if ! vnc_solo_local "$PORT" > "$CORRIDA/vnc-escucha.txt"; then
        cat "$CORRIDA/vnc-escucha.txt"
        die "el VNC de la VM no escucha solo en 127.0.0.1:$PORT; apago la VM sin enviar teclas"
    fi
    vnc info || true
    vnc captura "$CORRIDA/pantalla-arranque.png" || true
    { echo "\$ vmrun captureScreen"; "$VMRUN" -T fusion captureScreen "$VMX" "$CORRIDA/vmrun-arranque.png" 2>&1; } \
        >> "$VNC" || true
    vnc teclas spc || true
    if ! esperar_linea '^H8 vga patron escrito' 15; then
        echo "test-h8: la tecla por VNC no llegó; pulse Espacio en la ventana de la VM"
        esperar_linea '^H8 vga patron escrito' 600 || die "no se escribió el patrón"
    fi
    sleep 2
    vnc captura "$CORRIDA/pantalla-patron.png" || true
    esperar_linea '^H8 teclado listo' 60 || die "la sonda no llegó a «teclado listo»"
    sleep 1
    ANTES=$(grep -ac '^H8 irq1 n=' "$LOG" || true)
    vnc teclas a shift+a ctrl+a esc f5 f12 home end pgup pgdn insert delete caps_lock a caps_lock ret up || true
    sleep 2
    DESPUES=$(grep -ac '^H8 irq1 n=' "$LOG" || true)
    echo "lineas_irq1_por_vnc=$((DESPUES - ANTES))" >> "$VNC"
    cp "$LOG" "$CORRIDA/serial-tras-vnc.log"
    echo "test-h8: fase manual. Pulse las teclas de test/h8/README.md en la ventana de la VM;"
    echo "         al terminar: touch out/B-h8/fin"
    start=$SECONDS
    while [ ! -f "$IMG/fin" ] && [ $((SECONDS - start)) -lt 900 ]; do sleep 1; done
    "$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true
    trap - EXIT
    rc=0
    BINARIOS="out/B-h8/os2sel4.iso out/B-h8/kernel.elf32 out/B-h8/roottask.elf"
fi

tr -d '\r' < "$LOG" > "$CORRIDA/serial.log"
cp "$COM1_LOG" "$CORRIDA/com1.log"
{
    echo "commit $(git -C "$ROOT" rev-parse HEAD)"
    echo "cambios sin commit:"
    git -C "$ROOT" status --short
} > "$CORRIDA/commit.txt"
(cd "$ROOT" && for f in $BINARIOS; do shasum -a 256 "$f"; done) > "$CORRIDA/sha256.txt"
python3 "$ROOT/scripts/h8r1_comprobar.py" "$CONFIG" "$CORRIDA" | tee "$CORRIDA/resumen.txt" || rc=1
echo "rc=$rc" >> "$CORRIDA/resumen.txt"
echo "test-h8: corrida guardada en ${CORRIDA#"$ROOT"/}"
exit $rc
