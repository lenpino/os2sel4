#!/usr/bin/env bash
# Validation of the interactive image h8i in B (Spec H8, R5; D-315).
#
# Usage: scripts/test-h8i.sh B [--manual]
#   VMware Fusion with the VNC server of the VM on 127.0.0.1:5971 only
#   (RemoteDisplay.vnc.ip, in a copy of the .vmx for this run; R5 checked
#   that without it Fusion listens on every interface).
#   1. Waits for ECO.EXE, checks the VNC address (or powers the VM off and
#      fails) and saves a capture.
#   2. Sends the keys of scripts/h8t_qemu.py (except Esc) by VNC and checks
#      each one by COM2 (scripts/h8i_vnc.py); saves a capture.
#   3. Only with --manual: the window of the VM opens (gui) and the script
#      waits until out/B-h8i/fin exists (or H8I_ESPERA seconds, 1800 by
#      default) while the user follows the checklist of test/h8i/README.md
#      with the keyboard of the Mac and the mouse in the window, ending with
#      Esc.
#   4. If ECO.EXE has not ended, sends Esc by VNC; saves a last capture and
#      powers the VM off.
# Without --manual (the automatic phase, part of run-B of scripts/ci.sh
# since the maintenance after H8, pending 16) the VM runs without a window
# (nogui) and steps 1, 2 and 4 run alone.
# Keeps everything in out/corridas/h8r5/<date and time>-B/ with the commit
# and the SHA-256 of the binaries, leaves serial.log and com1.log in
# out/B-h8i/ for scripts/ci.sh, and prints the summary of
# scripts/h8i_comprobar.py (--automatica without --manual). Exits with 0 if
# the VNC keys matched, ECO.EXE ended with 0 after Esc and the checker found
# no failure.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "uso: scripts/test-h8i.sh B [--manual] (la imagen interactiva necesita VT-x)"
MANUAL=0
case "${2:-}" in
    "") ;;
    --manual) MANUAL=1 ;;
    *) die "opción desconocida «${2}» (use --manual u omítala)" ;;
esac
in_container && die "test-h8i.sh corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
IMG="$ROOT/out/B-h8i"
ISO="$IMG/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-h8i/os2sel4.iso; ejecute scripts/build.sh B h8i"
PORT=5971
CORRIDA="$ROOT/out/corridas/h8r5/$(date +%Y-%m-%dT%H%M%S)-B"
mkdir -p "$CORRIDA"
VM_DIR="$IMG/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$IMG/serial.log"
COM1_LOG="$IMG/com1.log"
if "$VMRUN" -T fusion list | grep -qF "$VMX"; then
    "$VMRUN" -T fusion stop "$VMX" hard
fi
rm -rf "$VM_DIR" "$IMG/fin"
mkdir -p "$VM_DIR"
rm -f "$LOG" "$COM1_LOG"
sed -e "s|@ISO@|$ISO|" -e "s|@SERIAL_LOG@|$LOG|" -e "s|@COM1_LOG@|$COM1_LOG|" \
    "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$VMX"
cat >> "$VMX" <<VMX

# Spec H8, R5 (D-315): VNC server of the VM for this run only, on 127.0.0.1.
RemoteDisplay.vnc.enabled = "TRUE"
RemoteDisplay.vnc.port = "$PORT"
RemoteDisplay.vnc.ip = "127.0.0.1"
VMX
echo "Fusion: $("$VMRUN" | grep -m1 'vmrun version')"
trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true' EXIT
if [ "$MANUAL" = 1 ]; then
    "$VMRUN" -T fusion start "$VMX" gui
else
    "$VMRUN" -T fusion start "$VMX" nogui
fi
touch "$LOG" "$COM1_LOG"

esperar_linea() {
    local patron=$1 limite=$2 start=$SECONDS
    while [ $((SECONDS - start)) -lt "$limite" ]; do
        tr -d '\r' < "$LOG" | grep -aqE "$patron" && return 0
        sleep 1
    done
    return 1
}
vnc() { python3 "$ROOT/scripts/h8_vnc.py" 127.0.0.1 "$PORT" "$@"; }

RC=0
esperar_linea '^os2: exec ECO\.EXE ' 120 || die "ECO.EXE no arrancó (ver $LOG)"
sleep 3
# Decision 4 of the review of R5: only 127.0.0.1, or the VM is powered off
# (the trap) and the run fails before any key is sent.
if ! vnc_solo_local "$PORT" > "$CORRIDA/vnc-escucha.txt"; then
    cat "$CORRIDA/vnc-escucha.txt"
    die "el VNC de la VM no escucha solo en 127.0.0.1:$PORT; apago la VM sin enviar teclas"
fi
cat "$CORRIDA/vnc-escucha.txt"
vnc captura "$CORRIDA/pantalla-inicio.png" || RC=1

echo "== teclas por VNC (D-315)"
python3 -I "$ROOT/scripts/h8i_vnc.py" "$PORT" "$LOG" "$CORRIDA" || RC=1
sleep 1
vnc captura "$CORRIDA/pantalla-tras-vnc.png" || RC=1
tr -d '\r' < "$LOG" > "$CORRIDA/serial-tras-vnc.log"

if [ "$MANUAL" = 1 ]; then
    echo "test-h8i: fase manual. Siga la lista de test/h8i/README.md en la ventana de la VM;"
    echo "          termine con Esc y después: touch out/B-h8i/fin"
    start=$SECONDS
    while [ ! -f "$IMG/fin" ] && [ $((SECONDS - start)) -lt "${H8I_ESPERA:-1800}" ]; do sleep 1; done
    [ -f "$IMG/fin" ] || echo "test-h8i: fase manual vencida sin out/B-h8i/fin (${H8I_ESPERA:-1800} s)"
fi
if ! tr -d '\r' < "$LOG" | grep -aqE '^os2: fin pid=[0-9]+ motivo=exit codigo='; then
    echo "test-h8i: ECO.EXE no terminó; envío Esc por VNC"
    python3 -I "$ROOT/scripts/h8i_vnc.py" "$PORT" "$LOG" "$CORRIDA" esc || RC=1
    esperar_linea '^os2: fin pid=[0-9]+ motivo=exit codigo=' 20 || true
fi
vnc captura "$CORRIDA/pantalla-final.png" || true
sleep 2
"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true
trap - EXIT

tr -d '\r' < "$LOG" > "$CORRIDA/serial.log"
cp "$COM1_LOG" "$CORRIDA/com1.log"
{
    echo "commit $(git -C "$ROOT" rev-parse HEAD)"
    echo "cambios sin commit:"
    git -C "$ROOT" status --short
} > "$CORRIDA/commit.txt"
(cd "$ROOT" && for f in out/B-h8i/os2sel4.iso out/B-h8i/kernel.elf32 out/B-h8i/roottask.elf out/guest/ECO.EXE; do
    shasum -a 256 "$f"; done) > "$CORRIDA/sha256.txt"
MODO=()
[ "$MANUAL" = 1 ] || MODO=(--automatica)
python3 -I "$ROOT/scripts/h8i_comprobar.py" ${MODO[@]+"${MODO[@]}"} "$CORRIDA" | tee "$CORRIDA/resumen.txt" || RC=1
echo "rc=$RC" >> "$CORRIDA/resumen.txt"
echo "test-h8i: corrida guardada en ${CORRIDA#"$ROOT"/}"
exit "$RC"
