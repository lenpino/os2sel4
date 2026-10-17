#!/usr/bin/env bash
# Prueba de integración de la imagen S7 (Spec S7, R6).
#
# Uso: scripts/test-s7.sh A [--tcg] | B
#   A        macOS, QEMU de Homebrew (QEMU_X86) con -accel hvf; límite de 60 s.
#   A --tcg  en el contenedor, sin aceleración; límite de 120 s. Desde macOS
#            se reejecuta allí automáticamente.
#   B        macOS, VMware Fusion con el mecanismo de S1; límite de 60 s.
#
# Requiere la imagen de scripts/build.sh <config> s7. Termina con código 0 si
# serial.log (COM2) contiene, en este orden, «S3 servidor memory listo»,
# «S3 servidor objects listo» (marcador de la Spec S8, decisión 26),
# «S3 servidor console listo», «S3 servidor os2 listo» y «S7 OK <config>», y
# com1.log (COM1) cumple scripts/com1_lineas.py (líneas completas desde
# «S7 consola»; sin líneas «S3 »). El recorte corre en el contenedor.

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
    "S7 OK $CONFIG"
)

# Verdadero si serial.log contiene las líneas esperadas en orden.
en_orden() {
    local log=$1 previa=0 linea n
    for linea in "${ESPERADO[@]}"; do
        n=$(tr -d '\r' < "$log" | grep -anxF -m1 "$linea" | cut -d: -f1) || return 1
        [ -n "$n" ] && [ "$n" -gt "$previa" ] || return 1
        previa=$n
    done
}

# Línea de fallo que termina la prueba antes del límite.
fallo() {
    tr -d '\r' < "$1" | grep -aE -m1 '^(S3 (FALLA|FALLO SERVIDOR|arranque detenido)|S7 FALLA)|^consola: ' || true
}

# Recorte de com1.log en el contenedor; ruta relativa a la raíz.
com1_ok() {
    container_run python3 scripts/com1_lineas.py "${1#"$ROOT"/}"
}

esperar() {
    local log=$1 com1=$2 timeout=$3 pid=${4:-} start=$SECONDS f
    while [ $((SECONDS - start)) -lt "$timeout" ]; do
        if en_orden "$log"; then
            sleep 1
            echo "test-s7: «S7 OK ${CONFIG}» y las líneas previas en orden, en $((SECONDS - start)) s"
            com1_ok "$com1"
            return
        fi
        f=$(fallo "$log")
        if [ -n "$f" ]; then
            sleep 1
            echo "test-s7: $f" >&2
            return 1
        fi
        if [ -n "$pid" ] && ! kill -0 "$pid" 2>/dev/null; then
            echo "test-s7: el emulador terminó sin las líneas esperadas" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-s7: no aparecieron las líneas esperadas en $timeout s" >&2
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
    IMG="$ROOT/out/A-s7"
    [ -f "$IMG/kernel.elf32" ] && [ -f "$IMG/roottask.elf" ] \
        || die "faltan imágenes en out/A-s7; ejecute scripts/build.sh A s7"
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
    esperar "$LOG" "$COM1_LOG" "$TIMEOUT" "$QEMU_PID"
    exit $?
fi

# B: VMware Fusion, como scripts/run-fusion.sh.
in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-s7/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-s7/os2sel4.iso; ejecute scripts/build.sh B s7"
VM_DIR="$ROOT/out/B-s7/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-s7/serial.log"
COM1_LOG="$ROOT/out/B-s7/com1.log"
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
esperar "$LOG" "$COM1_LOG" 60 || rc=$?
tr -d '\r' < "$LOG" | grep -av '^\s*$'
exit $rc
