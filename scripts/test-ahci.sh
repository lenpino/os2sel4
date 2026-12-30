#!/usr/bin/env bash
# Runs the AHCI probe of Spec SB (test/ahci/), steps 1 and 2, and checks its
# record and the disk image.
#
# Usage: scripts/test-ahci.sh --tcg | A | B
#   --tcg  A without acceleration, inside the container (the early part of SB1).
#   A      macOS, QEMU with hvf; the disk on ich9-ahci.
#   B      macOS, VMware Fusion; the disk on sata0:0 and the boot ISO on IDE.
#
# It only shows whether the steps work: no time is reported (Spec SB, 5). Needs
# scripts/build.sh A|B ahci. Not in scripts/ci.sh.
#
# The disk (out/disks/ahci-<mode>.img, scripts/h9_imagen.py base) is made again
# before the run. The probe writes no sector: its SHA-256 must not change.
# The run is kept in out/corridas/sb1/<date and time>-<mode>/.

set -euo pipefail
source "$(dirname "$0")/common.sh"

USO="uso: scripts/test-ahci.sh --tcg|A|B"
[ $# = 1 ] || die "$USO"
case "$1" in
    --tcg) MODO=A-tcg; CONFIG=A; container_exec "$0" "$@" ;;
    A) MODO=A-hvf; CONFIG=A ;;
    B) MODO=B; CONFIG=B ;;
    *) die "$USO" ;;
esac
[ "$MODO" = A-tcg ] || ! in_container || die "test-ahci.sh $CONFIG corre en macOS"

IMG="$ROOT/out/$CONFIG-ahci"
[ -f "$IMG/kernel.elf32" ] || die "falta out/$CONFIG-ahci; ejecute scripts/build.sh $CONFIG ahci"
LOG="$IMG/serial.log"
DISCO="$ROOT/out/disks/ahci-$MODO.img"
CORRIDA="$ROOT/out/corridas/sb1/$(date +%Y-%m-%dT%H%M%S)-$MODO"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
VMX="$IMG/vm/os2sel4.vmx"
mkdir -p "$CORRIDA" "${DISCO%/*}"
sumas() { if command -v sha256sum >/dev/null; then sha256sum "$@"; else shasum -a 256 "$@"; fi; }
sha() { sumas "$1" | cut -d' ' -f1; }

rm -f "$DISCO" "$LOG"
python3 "$ROOT/scripts/h9_imagen.py" base "$DISCO"
ANTES=$(sha "$DISCO")

# The line of the end is matched whole, so that it is complete in the log. In B
# the lines end in CR LF.
esperar_fin() {
    for _ in $(seq 1 120); do
        if grep -qE '^AHCI detenida motivo=.+$' "$LOG" 2>/dev/null; then sleep 1; return 0; fi
        [ -z "${QPID:-}" ] || kill -0 "$QPID" 2>/dev/null || return 1
        sleep 1
    done
    return 1
}

RC=0
if [ "$CONFIG" = A ]; then
    TCG=()
    [ "$MODO" != A-tcg ] || TCG=(--tcg)
    "$ROOT/scripts/run-qemu.sh" ${TCG[@]+"${TCG[@]}"} --imagen ahci --disco "$DISCO" --ahci > "$CORRIDA/run-qemu.txt" 2>&1 &
    QPID=$!
    trap 'kill "$QPID" 2>/dev/null || true; wait "$QPID" 2>/dev/null || true' EXIT
    esperar_fin || RC=1
    kill "$QPID" 2>/dev/null || true
    wait "$QPID" 2>/dev/null || true
    trap - EXIT
    grep -o 'QEMU emulator version [0-9.]*' "$CORRIDA/run-qemu.txt" | head -1 > "$CORRIDA/maquina.txt" || true
else
    [ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
    rm -rf "$IMG/vm"
    mkdir -p "$IMG/vm"
    python3 -I "$ROOT/scripts/h9_imagen.py" vmdk "$DISCO" "${DISCO%.img}.vmdk" > /dev/null
    sed -e "s|@ISO@|$IMG/os2sel4.iso|" -e "s|@SERIAL_LOG@|$LOG|" -e "s|@COM1_LOG@|$IMG/com1.log|" \
        "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$VMX"
    cat >> "$VMX" <<VMX

# Spec SB, 4.1: raw disk image on the AHCI controller, for this run only.
sata0.present = "TRUE"
sata0:0.present = "TRUE"
sata0:0.deviceType = "disk"
sata0:0.fileName = "${DISCO%.img}.vmdk"
sata0:0.startConnected = "TRUE"
VMX
    trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true' EXIT
    "$VMRUN" -T fusion start "$VMX" nogui
    touch "$LOG"
    esperar_fin || RC=1
    "$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true
    trap - EXIT
    # The image is read only after vmware-vmx has released the disk.
    for _ in $(seq 1 30); do
        "$VMRUN" -T fusion list | grep -qF "$VMX" || break
        sleep 1
    done
    "$VMRUN" | grep -m1 'vmrun version' > "$CORRIDA/maquina.txt" || true
    grep '^sata0' "$VMX" | sed 's|"/.*/|"|' > "$CORRIDA/vmx-sata.txt"
fi
if command -v sw_vers >/dev/null; then sw_vers >> "$CORRIDA/maquina.txt"; fi
DESPUES=$(sha "$DISCO")

tr -d '\r' < "$LOG" > "$CORRIDA/serial.log"
{
    echo "commit $(git -C "$ROOT" rev-parse HEAD)"
    echo "cambios sin commit:"
    git -C "$ROOT" status --short
} > "$CORRIDA/commit.txt"
(cd "$ROOT" && sumas "out/$CONFIG-ahci/kernel.elf32" "out/$CONFIG-ahci/roottask.elf") > "$CORRIDA/sha256.txt"
{
    [ "$RC" = 0 ] || echo "FALLA  la sonda no terminó en 120 s"
    python3 -I "$ROOT/scripts/ahci_comprobar.py" "$CORRIDA/serial.log" "$DISCO" || RC=1
    echo "== imagen de disco, SHA-256"
    echo "antes   $ANTES"
    echo "despues $DESPUES"
    if [ "$ANTES" = "$DESPUES" ]; then echo "ok     la imagen no cambió"; else echo "FALLA  la imagen cambió"; RC=1; fi
    echo "rc=$RC"
} > "$CORRIDA/resumen.txt" || true
cat "$CORRIDA/resumen.txt"
echo "test-ahci: corrida guardada en ${CORRIDA#"$ROOT"/}"
[ "$(tail -1 "$CORRIDA/resumen.txt")" = "rc=0" ]
