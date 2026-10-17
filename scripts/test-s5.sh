#!/usr/bin/env bash
# Prueba de integración de la imagen S5 (Spec S5, R6).
#
# Uso: scripts/test-s5.sh A [--tcg] | B
#   A        macOS, QEMU de Homebrew (QEMU_X86) con -accel hvf; límite de 60 s.
#   A --tcg  en el contenedor, sin aceleración; límite de 120 s. Desde macOS
#            se reejecuta allí automáticamente.
#   B        macOS, VMware Fusion con el mecanismo de S1 (registro serie);
#            límite de 60 s.
#
# Requiere la imagen de scripts/build.sh <config> s5. Termina con código 0 si
# serial.log (COM2) contiene, en este orden, «S3 servidor memory listo»,
# «S3 servidor objects listo» (marcador de la Spec S8, decisión 26),
# «S3 servidor console listo», «S3 servidor os2 listo» y «S5 OK <config>»; en
# B, además, diez «S5 probe OK» antes de «S5 OK B»; y ninguna línea que empiece
# por «memoria: ».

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

ESPERADO=(
    "S3 servidor memory listo"
    "S3 servidor objects listo"
    "S3 servidor console listo"
    "S3 servidor os2 listo"
    "S5 OK $CONFIG"
)
SONDAS=0
[ "$CONFIG" = B ] && SONDAS=10

# Verdadero si serial.log contiene las líneas esperadas en orden, las sondas
# antes de «S5 OK» y ninguna línea «memoria: ».
completo() {
    local log=$1 previa=0 linea n ok
    for linea in "${ESPERADO[@]}"; do
        n=$(tr -d '\r' < "$log" | grep -anxF -m1 "$linea" | cut -d: -f1) || return 1
        [ -n "$n" ] && [ "$n" -gt "$previa" ] || return 1
        previa=$n
    done
    ok=$(tr -d '\r' < "$log" | head -n "$previa" | grep -acxF "S5 probe OK" || true)
    [ "$ok" -eq "$SONDAS" ] || return 1
    ! tr -d '\r' < "$log" | grep -aq '^memoria: '
}

# Línea de fallo que termina la prueba antes del límite.
fallo() {
    tr -d '\r' < "$1" | grep -aE -m1 '^(S5 FALLA|S5 probe FALLA|memoria: |S3 FALLO SERVIDOR|S3 arranque detenido)' || true
}

esperar() {
    local log=$1 timeout=$2 pid=${3:-} start=$SECONDS f
    while [ $((SECONDS - start)) -lt "$timeout" ]; do
        if completo "$log"; then
            sleep 1
            if completo "$log"; then
                echo "test-s5: «S5 OK ${CONFIG}» y las líneas previas en orden, en $((SECONDS - start)) s"
                return 0
            fi
        fi
        f=$(fallo "$log")
        if [ -n "$f" ]; then
            sleep 1
            echo "test-s5: $f" >&2
            return 1
        fi
        if [ -n "$pid" ] && ! kill -0 "$pid" 2>/dev/null; then
            echo "test-s5: el emulador terminó sin las líneas esperadas" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-s5: no aparecieron las líneas esperadas en $timeout s" >&2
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
    IMG="$ROOT/out/A-s5"
    [ -f "$IMG/kernel.elf32" ] && [ -f "$IMG/roottask.elf" ] \
        || die "faltan imágenes en out/A-s5; ejecute scripts/build.sh A s5"
    LOG="$IMG/serial.log"
    COM1_LOG="$IMG/com1.log"
    : > "$LOG"
    : > "$COM1_LOG"
    echo "QEMU: $QEMU ($("$QEMU" --version | head -1))"
    "$QEMU" "${ACCEL[@]}" -m 1G -nographic -no-reboot \
        -kernel "$IMG/kernel.elf32" -append "$KERNEL_CMDLINE" -initrd "$IMG/roottask.elf" \
        -serial "file:$COM1_LOG" -serial "file:$LOG" -monitor none </dev/null >/dev/null 2>&1 &
    QEMU_PID=$!
    tail -n +1 -f "$LOG" &
    TAIL_PID=$!
    trap 'kill "$QEMU_PID" "$TAIL_PID" 2>/dev/null || true; wait "$QEMU_PID" "$TAIL_PID" 2>/dev/null || true' EXIT
    esperar "$LOG" "$TIMEOUT" "$QEMU_PID"
    exit $?
fi

# B: VMware Fusion, como scripts/run-fusion.sh.
in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-s5/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-s5/os2sel4.iso; ejecute scripts/build.sh B s5"
VM_DIR="$ROOT/out/B-s5/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-s5/serial.log"
COM1_LOG="$ROOT/out/B-s5/com1.log"
if "$VMRUN" -T fusion list | grep -qF "$VMX"; then
    "$VMRUN" -T fusion stop "$VMX" hard
fi
rm -rf "$VM_DIR"
mkdir -p "$VM_DIR"
rm -f "$LOG" "$COM1_LOG"
sed -e "s|@ISO@|$ISO|" -e "s|@SERIAL_LOG@|$LOG|" -e "s|@COM1_LOG@|$COM1_LOG|" \
    "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$VMX"
echo "Fusion: $("$VMRUN" | grep -m1 'vmrun version')"
"$VMRUN" -T fusion start "$VMX" nogui
trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true' EXIT
touch "$LOG" "$COM1_LOG"
rc=0
esperar "$LOG" 60 || rc=$?
tr -d '\r' < "$LOG" | grep -av '^\s*$'
exit $rc
