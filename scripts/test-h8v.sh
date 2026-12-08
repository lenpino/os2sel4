#!/usr/bin/env bash
# Integration test of the VGA text backend (Spec H8, R3; D-312, 2), in A.
#
# Usage: scripts/test-h8v.sh A
#   A   macOS, Homebrew QEMU (QEMU_X86) with -accel hvf, COM1 as a Unix
#       socket (the input of the terminal), COM2 to serial.log and a QMP
#       socket. scripts/h8v_qemu.py reads, after each case of h8vnat, the
#       real device memory at 0xB8000 and the cursor registers of the CRT
#       controller from QEMU and compares them with the screen it computes;
#       then it sends the key that lets h8vnat go on.
#
# Requires the image of scripts/build.sh A h8v. Exits with code 0 if the
# driver found every case equal to its expected screen, the markers of COM2
# are the six servers ready, the device memory line of the root task, the
# eight cases and «H8V OK A», no line starts with «H8V FALLA», «memoria: »
# (other than the budgets line), «objetos: », «consola: » nor «srvloop: »,
# and COM1 received no byte after the firmware (the image does not draw on
# COM1, D-311).
# Prints the measurements of console («consola med vga …») per case.
# Keeps the evidence in out/corridas/h8r3/<date and time>-A/ with the commit
# and the SHA-256 of the binaries, and copies serial.log and com1.log to
# out/A-h8v/ for scripts/ci.sh (run-A, since Spec H8, R4).

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = A ] || die "uso: scripts/test-h8v.sh A (R3 se comprueba en A, D-312)"
in_container && die "test-h8v.sh corre en macOS (QEMU con hvf)"

ESPERADO="S3 servidor time listo
S3 servidor memory listo
S3 servidor objects listo
S3 servidor proc listo
S3 memoria de dispositivo console 0xb8000 bytes=32768
S3 servidor console listo
S3 servidor os2 listo
H8V caso 1 celdas listo
H8V caso 2 una_celda listo
H8V caso 3 sin_cambio listo
H8V caso 4 caracteres listo
H8V caso 5 desplazamiento listo
H8V caso 6 tty listo
H8V caso 7 io_write listo
H8V caso 8 peor_caso listo
H8V OK A"

QEMU=${QEMU_X86:-$(brew --prefix qemu)/bin/qemu-system-x86_64}
[ -x "$QEMU" ] || die "no existe QEMU en «${QEMU}»"
IMG="$ROOT/out/A-h8v"
[ -f "$IMG/kernel.elf32" ] && [ -f "$IMG/roottask.elf" ] || die "faltan imágenes en out/A-h8v; ejecute scripts/build.sh A h8v"

DIR="$ROOT/out/corridas/h8r3/$(date +%Y-%m-%dT%H%M%S)-A"
mkdir -p "$DIR"
LOG="$DIR/serial.log"
COM1_LOG="$DIR/com1.log"   # written by the driver
SOCK="$IMG/com1.sock"
QMP="$IMG/qmp.sock"
: > "$LOG"
rm -f "$SOCK" "$QMP"
echo "QEMU: $QEMU ($("$QEMU" --version | head -1))"
"$QEMU" -accel hvf -cpu host -m 1G -nographic -no-reboot \
    -kernel "$IMG/kernel.elf32" -append "$KERNEL_CMDLINE" -initrd "$IMG/roottask.elf" \
    -serial "unix:$SOCK,server=on,wait=off" -serial "file:$LOG" -monitor none \
    -qmp "unix:$QMP,server=on,wait=off" </dev/null >/dev/null 2>&1 &
QEMU_PID=$!
trap 'kill "$QEMU_PID" 2>/dev/null || true; wait "$QEMU_PID" 2>/dev/null || true' EXIT

RC=0
python3 -I "$ROOT/scripts/h8v_qemu.py" "$QMP" "$SOCK" "$LOG" "$DIR" > "$DIR/conductor.txt" 2>&1 || RC=1
cat "$DIR/conductor.txt"

# The end of the process (H8V OK) after the last key.
fin=$((SECONDS + 30))
until tr -d '\r' < "$LOG" | grep -aq '^H8V \(OK\|FALLA\)' || [ $SECONDS -ge $fin ]; do sleep 1; done
sleep 1
kill "$QEMU_PID" 2>/dev/null || true
wait "$QEMU_PID" 2>/dev/null || true
trap - EXIT

# COM1 carries only the keys of the driver: the image does not draw on it
# (D-311). The driver keeps what it received from COM1 in com1.log; the
# firmware writes there before the kernel (SeaBIOS and iPXE, up to «Booting
# from ROM..», as in R1), and nothing may follow that line.
if ! python3 -I - "$COM1_LOG" <<'PY'
import sys
try:
    b = open(sys.argv[1], "rb").read()
except OSError:
    sys.exit("falta com1.log")
i = b.rfind(b"Booting from ROM..")
resto = b if i < 0 else b[i + len(b"Booting from ROM.."):]
if resto.strip():
    sys.exit(f"COM1 recibió {len(resto)} bytes después del firmware: {resto[:80]!r}")
print(f"test-h8v: COM1 sin bytes de la imagen ({len(b)} bytes del firmware)")
PY
then
    echo "test-h8v: COM1 no está limpio" >&2
    RC=1
fi

marcas=$(tr -d '\r' < "$LOG" | grep -aE '^(S3 memoria de dispositivo |S3 servidor |H8V caso |H8V OK)' | sed 's/ fallo$/ fallo/')
if [ "$marcas" != "$ESPERADO" ]; then
    echo "test-h8v: marcadores distintos de los esperados:" >&2
    diff <(echo "$ESPERADO") <(echo "$marcas") >&2 || true
    RC=1
fi
mal=$(tr -d '\r' < "$LOG" | sin_presupuestos | grep -aE '^(H8V FALLA|memoria: |objetos: |consola: |srvloop: |S3 FALLO SERVIDOR|S3 arranque detenido|S3 FALLA)' || true)
if [ -n "$mal" ]; then
    echo "test-h8v: líneas de fallo en COM2:" >&2
    echo "$mal" >&2
    RC=1
fi

echo "== mediciones de console por caso (consola med vga)"
tr -d '\r' < "$LOG" | grep -aE '^(H8V med |consola med vga )' | tee "$DIR/mediciones.txt"

git -C "$ROOT" rev-parse HEAD > "$DIR/commit.txt"
git -C "$ROOT" status --short >> "$DIR/commit.txt"
(cd "$IMG" && shasum -a 256 kernel.elf32 roottask.elf) > "$DIR/sha256.txt"
# scripts/ci.sh (run-A) takes the serial logs from out/A-h8v/, like the other tests.
cp "$LOG" "$IMG/serial.log"
cp "$COM1_LOG" "$IMG/com1.log" 2>/dev/null || : > "$IMG/com1.log"
echo "test-h8v: evidencia en ${DIR#"$ROOT"/}"
if [ "$RC" = 0 ]; then
    echo "test-h8v: «H8V OK A», los 8 casos iguales a la pantalla esperada"
fi
exit "$RC"
