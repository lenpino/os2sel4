#!/usr/bin/env bash
# Integration test of the PS/2 keyboard backend (Spec H8, R4; D-309, D-312,
# 1, D-316, D-317), in A.
#
# Usage: scripts/test-h8t.sh A
#   A   macOS, Homebrew QEMU (QEMU_X86) with -accel hvf, COM1 to com1.log,
#       COM2 to serial.log and a QMP socket. scripts/h8t_qemu.py sends the
#       keys with QMP send-key and compares the KBDKEYINFO that TEXT32 builds
#       from the outputs of text.key_read with the values observed in ArcaOS.
#
# Requires the image of scripts/build.sh A h8t. Exits with code 0 if the
# driver found every key as expected, the markers of COM2 are the six
# servers ready, the device memory line of the root task, «H8T listo», the
# keys, «H8T fin» and «H8T OK A», no line starts with «H8T FALLA»,
# «memoria: » (other than the budgets line), «objetos: », «consola: » nor
# «srvloop: », and COM1 has nothing after the firmware. Prints the counters
# of the backend («consola ps2 …»). Keeps the evidence in
# out/corridas/h8r4/<date and time>-A/ with the commit and the SHA-256 of
# the binaries, and copies serial.log and com1.log to out/A-h8t/.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = A ] || die "uso: scripts/test-h8t.sh A (R4 se comprueba en A, D-312)"
in_container && die "test-h8t.sh corre en macOS (QEMU con hvf)"

N=$(sed -n 's/^#define H8T_TECLAS \([0-9]*\)u$/\1/p' "$ROOT/test/h8t/h8t.h")
TECLAS_ESPERADAS=$(for ((i = 0; i < N; i++)); do echo "H8T tecla n=$i"; done)
ESPERADO="S3 servidor time listo
S3 servidor memory listo
S3 servidor objects listo
S3 servidor proc listo
S3 memoria de dispositivo console 0xb8000 bytes=32768
S3 servidor console listo
S3 servidor os2 listo
H8T listo
$TECLAS_ESPERADAS
H8T fin
H8T OK A"

QEMU=${QEMU_X86:-$(brew --prefix qemu)/bin/qemu-system-x86_64}
[ -x "$QEMU" ] || die "no existe QEMU en «${QEMU}»"
IMG="$ROOT/out/A-h8t"
[ -f "$IMG/kernel.elf32" ] && [ -f "$IMG/roottask.elf" ] || die "faltan imágenes en out/A-h8t; ejecute scripts/build.sh A h8t"

DIR="$ROOT/out/corridas/h8r4/$(date +%Y-%m-%dT%H%M%S)-A"
mkdir -p "$DIR"
LOG="$DIR/serial.log"
COM1_LOG="$DIR/com1.log"
QMP="$IMG/qmp.sock"
: > "$LOG"
: > "$COM1_LOG"
rm -f "$QMP"
echo "QEMU: $QEMU ($("$QEMU" --version | head -1))"
"$QEMU" -accel hvf -cpu host -m 1G -nographic -no-reboot \
    -kernel "$IMG/kernel.elf32" -append "$KERNEL_CMDLINE" -initrd "$IMG/roottask.elf" \
    -serial "file:$COM1_LOG" -serial "file:$LOG" -monitor none \
    -qmp "unix:$QMP,server=on,wait=off" </dev/null >/dev/null 2>&1 &
QEMU_PID=$!
trap 'kill "$QEMU_PID" 2>/dev/null || true; wait "$QEMU_PID" 2>/dev/null || true' EXIT

RC=0
python3 -I "$ROOT/scripts/h8t_qemu.py" "$QMP" "$LOG" "$DIR" > "$DIR/conductor.txt" 2>&1 || RC=1
cat "$DIR/conductor.txt"

fin=$((SECONDS + 30))
until tr -d '\r' < "$LOG" | grep -aq '^H8T \(OK\|FALLA\)' || [ $SECONDS -ge $fin ]; do sleep 1; done
sleep 1
kill "$QEMU_PID" 2>/dev/null || true
wait "$QEMU_PID" 2>/dev/null || true
trap - EXIT

# COM1: only the firmware (SeaBIOS and iPXE, up to «Booting from ROM..»).
if ! python3 -I - "$COM1_LOG" <<'PY'
import sys
b = open(sys.argv[1], "rb").read()
i = b.rfind(b"Booting from ROM..")
resto = b if i < 0 else b[i + len(b"Booting from ROM.."):]
if resto.strip():
    sys.exit(f"COM1 recibió {len(resto)} bytes después del firmware: {resto[:80]!r}")
print(f"test-h8t: COM1 sin bytes de la imagen ({len(b)} bytes del firmware)")
PY
then
    echo "test-h8t: COM1 no está limpio" >&2
    RC=1
fi

marcas=$(tr -d '\r' < "$LOG" | grep -aE '^(S3 memoria de dispositivo |S3 servidor |H8T listo|H8T tecla n=[0-9]+|H8T fin|H8T OK)' | sed -E 's/^(H8T tecla n=[0-9]+) .*/\1/')
if [ "$marcas" != "$ESPERADO" ]; then
    echo "test-h8t: marcadores distintos de los esperados:" >&2
    diff <(echo "$ESPERADO") <(echo "$marcas") >&2 || true
    RC=1
fi
mal=$(tr -d '\r' < "$LOG" | sin_presupuestos | grep -aE '^(H8T FALLA|memoria: |objetos: |consola: |srvloop: |S3 FALLO SERVIDOR|S3 arranque detenido|S3 FALLA)' || true)
if [ -n "$mal" ]; then
    echo "test-h8t: líneas de fallo en COM2:" >&2
    echo "$mal" >&2
    RC=1
fi

echo "== contadores del backend PS/2"
tr -d '\r' < "$LOG" | grep -aE '^(consola ps2 |H8T estadisticas )' | tee "$DIR/contadores.txt"

git -C "$ROOT" rev-parse HEAD > "$DIR/commit.txt"
git -C "$ROOT" status --short >> "$DIR/commit.txt"
(cd "$IMG" && shasum -a 256 kernel.elf32 roottask.elf) > "$DIR/sha256.txt"
cp "$LOG" "$IMG/serial.log"
cp "$COM1_LOG" "$IMG/com1.log"
echo "test-h8t: evidencia en ${DIR#"$ROOT"/}"
if [ "$RC" = 0 ]; then
    echo "test-h8t: «H8T OK A», las $N teclas con el KBDKEYINFO esperado"
fi
exit "$RC"
