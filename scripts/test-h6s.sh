#!/usr/bin/env bash
# Integration test of the text session image (Spec H6, R5).
#
# Usage: scripts/test-h6s.sh A [--tcg] | B
#   A        macOS, Homebrew QEMU (QEMU_X86) with -accel hvf; 60 s limit.
#   A --tcg  in the container, without acceleration; 120 s limit. From macOS
#            it re-runs itself there automatically.
#   B        macOS, VMware Fusion with the S1 mechanism (serial log); 60 s
#            limit.
#
# Requires the image of scripts/build.sh <config> h6s. Exits with code 0 if
# the markers of serial.log (COM2), the lines starting with «S3 servidor »,
# «H6S caso » or «H6S OK», are exactly: the six servers ready, the
# cases of h6snat in order (test/h6s/README.md) and «H6S OK <config>»; and if
# no line starts with «H6S FALLA», «memoria: » (other than the budgets line,
# Spec S11), «objetos: », «consola: » nor «srvloop: ». The measurements «H6S
# med …» (D-271, 7) are printed at the end, without a threshold.
# COM1 is a Unix socket (Spec H6, R6): QEMU with -serial unix:…,server and
# Fusion with serial0.fileType = "pipe". scripts/h6s_puente.py connects to
# it, writes com1.log and sends the keys of the cases when their markers
# appear on COM2.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
check_config "$CONFIG"
TCG=0
case "${2:-}" in
    "") ;;
    --tcg) [ "$CONFIG" = A ] || die "--tcg solo existe en A"; TCG=1 ;;
    *) die "opción desconocida «${2}»" ;;
esac

ESPERADO="S3 servidor time listo
S3 servidor memory listo
S3 servidor objects listo
S3 servidor proc listo
S3 servidor console listo
S3 servidor os2 listo
H6S caso 1 flujo OK
H6S caso 2 consultas OK
H6S caso 3 redibujo OK
H6S caso 4 una_peticion OK
H6S caso 5 sin_cambio OK
H6S caso 6 una_celda OK
H6S caso 7 tty_largo OK
H6S caso 8 io_pantalla OK
H6S caso 9 errores OK
H6S caso 10 diagnostico OK
H6S caso 11 teclado OK
H6S caso 12 peor_caso OK
H6S caso 13 teclas OK
H6S caso 14 humano OK
H6S caso 15 linea OK
H6S OK $CONFIG"

marcadores() {
    tr -d '\r' < "$1" | grep -aE '^(S3 servidor |H6S caso |H6S OK)' || true
}

completo() {
    [ "$(marcadores "$1")" = "$ESPERADO" ]
}

# Failure line that ends the test before the limit.
fallo() {
    tr -d '\r' < "$1" | sin_presupuestos | grep -aE -m1 '^(H6S FALLA|memoria: |objetos: |consola: |srvloop: |S3 FALLO SERVIDOR|S3 arranque detenido|S3 FALLA)' || true
}

esperar() {
    local log=$1 timeout=$2 pid=${3:-} start=$SECONDS f
    while [ $((SECONDS - start)) -lt "$timeout" ]; do
        f=$(fallo "$log")
        if [ -n "$f" ]; then
            sleep 1
            echo "test-h6s: $f" >&2
            return 1
        fi
        if completo "$log"; then
            sleep 1
            f=$(fallo "$log")
            if [ -z "$f" ] && completo "$log"; then
                time_ok "$log" "$CONFIG" >&2 || return 1
                echo "test-h6s: «H6S OK ${CONFIG}» con todos los casos, en $((SECONDS - start)) s"
                tr -d '\r' < "$log" | grep -a '^H6S med ' || true
                return 0
            fi
        fi
        if [ -n "$pid" ] && ! kill -0 "$pid" 2>/dev/null; then
            echo "test-h6s: el emulador terminó sin las líneas esperadas" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-h6s: no aparecieron las líneas esperadas en $timeout s" >&2
    echo "--- marcadores:" >&2
    marcadores "$log" >&2
    return 1
}

if [ "$CONFIG" = A ]; then
    TCG_CPU=(-cpu "Haswell-noTSX,-vme,+pdpe1gb,-pcid,-invpcid,-tsc-deadline,+syscall,+lm,enforce")
    if [ "$TCG" = 1 ]; then
        container_exec "$0" "$@"
        QEMU=qemu-system-x86_64
        TIMEOUT=120
        ACCEL=("${TCG_CPU[@]}")
    else
        in_container && die "la variante hvf corre en macOS; dentro del contenedor use --tcg"
        QEMU=${QEMU_X86:-$(brew --prefix qemu)/bin/qemu-system-x86_64}
        TIMEOUT=60
        ACCEL=(-accel hvf -cpu host)
    fi
    [ -x "$QEMU" ] || command -v "$QEMU" >/dev/null || die "no existe QEMU en «${QEMU}»"
    IMG="$ROOT/out/A-h6s"
    [ -f "$IMG/kernel.elf32" ] && [ -f "$IMG/roottask.elf" ] \
        || die "faltan imágenes en out/A-h6s; ejecute scripts/build.sh A h6s"
    LOG="$IMG/serial.log"
    COM1_LOG="$IMG/com1.log"
    SOCK="$IMG/com1.sock"
    : > "$LOG"
    : > "$COM1_LOG"
    rm -f "$SOCK"
    echo "QEMU: $QEMU ($("$QEMU" --version | head -1))"
    "$QEMU" "${ACCEL[@]}" -m 1G -nographic -no-reboot \
        -kernel "$IMG/kernel.elf32" -append "$KERNEL_CMDLINE" -initrd "$IMG/roottask.elf" \
        -serial "unix:$SOCK,server=on,wait=off" -serial "file:$LOG" -monitor none </dev/null >/dev/null 2>&1 &
    QEMU_PID=$!
    python3 "$ROOT/scripts/h6s_puente.py" "$SOCK" "$COM1_LOG" "$LOG" &
    PUENTE_PID=$!
    tail -n +1 -f "$LOG" &
    TAIL_PID=$!
    trap 'kill "$QEMU_PID" "$TAIL_PID" "$PUENTE_PID" 2>/dev/null || true; wait "$QEMU_PID" "$TAIL_PID" "$PUENTE_PID" 2>/dev/null || true' EXIT
    esperar "$LOG" "$((TIMEOUT + 60))" "$QEMU_PID"
    exit $?
fi

# B: VMware Fusion, like scripts/run-fusion.sh.
in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-h6s/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-h6s/os2sel4.iso; ejecute scripts/build.sh B h6s"
VM_DIR="$ROOT/out/B-h6s/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-h6s/serial.log"
COM1_LOG="$ROOT/out/B-h6s/com1.log"
SOCK="$ROOT/out/B-h6s/com1.sock"
if "$VMRUN" -T fusion list | grep -qF "$VMX"; then
    "$VMRUN" -T fusion stop "$VMX" hard
fi
rm -rf "$VM_DIR"
mkdir -p "$VM_DIR"
rm -f "$LOG" "$COM1_LOG" "$SOCK"
# COM1 as a Unix socket served by Fusion (Spec H6, R6).
sed -e "s|@ISO@|$ISO|" -e "s|@SERIAL_LOG@|$LOG|" \
    -e 's|^serial0.fileType = "file"$|serial0.fileType = "pipe"|' \
    -e "s|^serial0.fileName = \"@COM1_LOG@\"$|serial0.fileName = \"$SOCK\"|" \
    "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$VMX"
echo 'serial0.pipe.endPoint = "server"' >> "$VMX"
grep -q "^serial0.fileName = \"$SOCK\"$" "$VMX" || die "no se pudo poner COM1 como socket en $VMX"
grep -q '^serial0.pipe.endPoint = "server"$' "$VMX" || die "no se pudo poner COM1 como socket en $VMX"
echo "Fusion: $("$VMRUN" | grep -m1 'vmrun version')"
"$VMRUN" -T fusion start "$VMX" nogui
touch "$LOG" "$COM1_LOG"
python3 "$ROOT/scripts/h6s_puente.py" "$SOCK" "$COM1_LOG" "$LOG" &
PUENTE_PID=$!
trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true; kill "$PUENTE_PID" 2>/dev/null || true' EXIT
rc=0
esperar "$LOG" 120 || rc=$?
tr -d '\r' < "$LOG" | grep -av '^\s*$'
exit $rc
