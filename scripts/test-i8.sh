#!/usr/bin/env bash
# The simple test of long duration of the bounded diagnosis of I-8 (step 2;
# test/i8/README.md): the native image i8, with i8espera and, in the mode
# «carga», i8gira, for 120 s of clock. Not in scripts/ci.sh.
#
# Usage: scripts/test-i8.sh A|B [carga|reposo]
#   A   macOS, Homebrew QEMU (QEMU_X86) with -accel hvf; 240 s limit.
#   B   macOS, VMware Fusion with the S1 mechanism (serial log); 240 s limit,
#       with the witness of the Mac (scripts/i8_testigo.py) outside the VM.
#
# Requires scripts/build.sh <config> i8 <mode>: the image of out/<config>-i8/
# must have been built with the same mode, which its first line «I8 inicio
# modo=…» shows. Exits with code 0 if COM2 has «I8 inicio modo=<mode>»,
# «I8 espera fin», «I8 gira fin» in the mode «carga», and «I8 FIN <mode>»;
# no line «I8 FALLA», «memoria: » (other than the budgets line), «objetos: »,
# «consola: » nor «srvloop: »; and if the lines of time pass
# scripts/time_comprobar.py. The gaps do not make it fail: they are the data.
# The run is kept in out/corridas/i8/<date>-<config>-<mode>/ with the SHA-256
# of the binaries, checked before the boot, COM1, COM2, and in B the
# vmware.log, the samples of the witness and its analysis.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
check_config "$CONFIG"
MODO=${2:-carga}
case "$MODO" in carga|reposo) ;; *) die "modo: carga o reposo, no «${MODO}»" ;; esac
in_container && die "test-i8 corre en macOS"
TIMEOUT=240
IMG="$ROOT/out/$CONFIG-i8"
LOG="$IMG/serial.log"
COM1_LOG="$IMG/com1.log"
CORRIDA="$ROOT/out/corridas/i8/$(date +%Y-%m-%dT%H%M%S)-$CONFIG-$MODO"
mkdir -p "$CORRIDA"
git -C "$ROOT" log -1 --format='commit %H' > "$CORRIDA/commit.txt"
git -C "$ROOT" status --short >> "$CORRIDA/commit.txt"

BINARIOS=("$IMG/kernel.elf32" "$IMG/roottask.elf")
[ "$CONFIG" = B ] && BINARIOS+=("$IMG/os2sel4.iso")
for f in "${BINARIOS[@]}"; do
    [ -f "$f" ] || die "falta $f; ejecute scripts/build.sh $CONFIG i8 $MODO"
done
(cd "$ROOT" && shasum -a 256 "${BINARIOS[@]#$ROOT/}") > "$CORRIDA/sha256.txt"
cat "$CORRIDA/sha256.txt"

fallo() {
    tr -d '\r' < "$1" | sin_presupuestos | grep -aE -m1 '^(I8 FALLA|memoria: |objetos: |consola: |srvloop: |S3 FALLO SERVIDOR|S3 arranque detenido|S3 FALLA)' || true
}

completo() {
    local t
    t=$(tr -d '\r' < "$1")
    grep -aq "^I8 inicio modo=$MODO " <<< "$t" && grep -aq '^I8 espera fin ' <<< "$t" \
        && { [ "$MODO" = reposo ] || grep -aq '^I8 gira fin ' <<< "$t"; } \
        && grep -aq "^I8 FIN $MODO edad_ms=" <<< "$t"
}

esperar() {
    local log=$1 pid=${2:-} start=$SECONDS f
    while [ $((SECONDS - start)) -lt "$TIMEOUT" ]; do
        f=$(fallo "$log")
        if [ -n "$f" ]; then
            echo "test-i8: $f" >&2
            return 1
        fi
        if grep -aq '^I8 inicio modo=' "$log" && ! grep -aq "^I8 inicio modo=$MODO " "$log"; then
            echo "test-i8: la imagen no es del modo $MODO: $(grep -a -m1 '^I8 inicio' "$log" | tr -d '\r')" >&2
            return 1
        fi
        if completo "$log"; then
            sleep 1
            time_ok "$log" "$CONFIG" >&2 || return 1
            echo "test-i8: $CONFIG $MODO completo en $((SECONDS - start)) s"
            return 0
        fi
        if [ -n "$pid" ] && ! kill -0 "$pid" 2>/dev/null; then
            echo "test-i8: el emulador terminó sin las líneas esperadas" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-i8: no aparecieron las líneas esperadas en $TIMEOUT s" >&2
    return 1
}

guardar() {
    tr -d '\r' < "$LOG" > "$CORRIDA/serial.log" 2>/dev/null || true
    cp "$COM1_LOG" "$CORRIDA/com1.log" 2>/dev/null || true
    tr -d '\r' < "$LOG" | grep -aE '^(I8 |time: medida tarde )' | sed 's/^/test-i8: /' || true
}

rc=0
if [ "$CONFIG" = A ]; then
    QEMU=${QEMU_X86:-$(brew --prefix qemu)/bin/qemu-system-x86_64}
    [ -x "$QEMU" ] || die "no existe QEMU en «${QEMU}»"
    : > "$LOG"
    : > "$COM1_LOG"
    echo "QEMU: $QEMU ($("$QEMU" --version | head -1))" | tee "$CORRIDA/maquina.txt"
    "$QEMU" -accel hvf -cpu host -m 1G -nographic -no-reboot \
        -kernel "$IMG/kernel.elf32" -append "$KERNEL_CMDLINE" -initrd "$IMG/roottask.elf" \
        -serial "file:$COM1_LOG" -serial "file:$LOG" -monitor none </dev/null >/dev/null 2>&1 &
    QEMU_PID=$!
    trap 'kill "$QEMU_PID" 2>/dev/null || true; wait "$QEMU_PID" 2>/dev/null || true' EXIT
    esperar "$LOG" "$QEMU_PID" || rc=$?
    guardar
    echo "rc=$rc" > "$CORRIDA/rc.txt"
    echo "test-i8: corrida guardada en ${CORRIDA#$ROOT/} (rc=$rc)"
    exit $rc
fi

# B: VMware Fusion, as scripts/test-st.sh, with the witness outside the VM.
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
VM_DIR="$IMG/vm"
VMX="$VM_DIR/os2sel4.vmx"
if "$VMRUN" -T fusion list | grep -qF "$VMX"; then
    "$VMRUN" -T fusion stop "$VMX" hard
fi
rm -rf "$VM_DIR"
mkdir -p "$VM_DIR"
rm -f "$LOG" "$COM1_LOG"
sed -e "s|@ISO@|$IMG/os2sel4.iso|" -e "s|@SERIAL_LOG@|$LOG|" -e "s|@COM1_LOG@|$COM1_LOG|" \
    "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$VMX"
touch "$LOG" "$COM1_LOG"
TESTIGO="$CORRIDA/testigo.txt"
python3 -I "$ROOT/scripts/i8_testigo.py" muestrear "$VMX" "$LOG" "$TESTIGO" &
TESTIGO_PID=$!
echo "Fusion: $("$VMRUN" | grep -m1 'vmrun version')" | tee "$CORRIDA/maquina.txt"
"$VMRUN" -T fusion start "$VMX" nogui
trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true; touch "$TESTIGO.fin"; wait "$TESTIGO_PID" 2>/dev/null || true' EXIT
esperar "$LOG" || rc=$?
touch "$TESTIGO.fin"
wait "$TESTIGO_PID" 2>/dev/null || true
"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true
sleep 1
guardar
cp "$VM_DIR/vmware.log" "$CORRIDA/vmware.log" 2>/dev/null || true
# The witness counts the bytes of COM2 as written, with their carriage returns.
cp "$LOG" "$CORRIDA/serial-crudo.log"
python3 -I "$ROOT/scripts/i8_testigo.py" analizar "$TESTIGO" "$CORRIDA/serial-crudo.log" | tee "$CORRIDA/testigo-analisis.txt" || true
echo "rc=$rc" > "$CORRIDA/rc.txt"
echo "test-i8: corrida guardada en ${CORRIDA#$ROOT/} (rc=$rc)"
exit $rc
