#!/usr/bin/env bash
# Runs the AHCI probe of Spec SB (test/ahci/), steps 1 and 2, in A without
# acceleration, and checks its record and the disk image.
#
# Usage: scripts/test-ahci.sh --tcg
#
# It is the early part of SB1 (Spec SB, 5): it only shows whether the steps
# work, and no time is reported. The variants with hvf and in Fusion come with
# the close of SB1. Needs scripts/build.sh A ahci. Not in scripts/ci.sh.
#
# The disk (out/disks/ahci.img, scripts/h9_imagen.py base) is made again
# before the run. The probe writes no sector: its SHA-256 must not change.
# The run is kept in out/corridas/sb1/<date and time>-A-tcg/.

set -euo pipefail
source "$(dirname "$0")/common.sh"

[ $# = 1 ] && [ "$1" = --tcg ] || die "uso: scripts/test-ahci.sh --tcg"
container_exec "$0" "$@"

IMG="$ROOT/out/A-ahci"
LOG="$IMG/serial.log"
DISCO="$ROOT/out/disks/ahci.img"
CORRIDA="$ROOT/out/corridas/sb1/$(date +%Y-%m-%dT%H%M%S)-A-tcg"
mkdir -p "$CORRIDA" "${DISCO%/*}"
sha() { sha256sum "$1" | cut -d' ' -f1; }

rm -f "$DISCO"
python3 "$ROOT/scripts/h9_imagen.py" base "$DISCO"
ANTES=$(sha "$DISCO")

"$ROOT/scripts/run-qemu.sh" --tcg --imagen ahci --disco "$DISCO" --ahci > "$CORRIDA/run-qemu.txt" 2>&1 &
QPID=$!
trap 'kill "$QPID" 2>/dev/null || true; wait "$QPID" 2>/dev/null || true' EXIT
RC=1
for _ in $(seq 1 120); do
    # The line of the end is matched whole, so that it is complete in the log.
    if grep -qE '^AHCI detenida motivo=.+$' "$LOG" 2>/dev/null; then RC=0; break; fi
    kill -0 "$QPID" 2>/dev/null || break
    sleep 1
done
sleep 1
kill "$QPID" 2>/dev/null || true
wait "$QPID" 2>/dev/null || true
trap - EXIT
DESPUES=$(sha "$DISCO")

tr -d '\r' < "$LOG" > "$CORRIDA/serial.log"
qemu-system-x86_64 --version | head -1 > "$CORRIDA/maquina.txt"
{
    echo "commit $(git -C "$ROOT" rev-parse HEAD)"
    echo "cambios sin commit:"
    git -C "$ROOT" status --short
} > "$CORRIDA/commit.txt"
(cd "$ROOT" && sha256sum out/A-ahci/kernel.elf32 out/A-ahci/roottask.elf) > "$CORRIDA/sha256.txt"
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
