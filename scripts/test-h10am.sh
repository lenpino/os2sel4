#!/usr/bin/env bash
# Measurements of H10a (Spec H10, H10a; D-343, 9, and its precision of 17
# December 2026; B only): the image h10am, where CARGAH10.EXE (CARGALAT of H7
# R2 with another child) loads its children from the FAT16 volume E: through
# files (test/h10am/README.md).
#
# Usage: scripts/test-h10am.sh B [RUNS [IMAGE]]
#   B      macOS, VMware Fusion with the disk in ide0:0; 120 s limit per run.
#   RUNS   boots of the image, 1 by default; each one makes 30 loads.
#   IMAGE  h10am (default: the children from E:) or h10amd (from the bootfs).
#
# Requires the image of scripts/build.sh B IMAGE. Every run rebuilds the disk
# (scripts/h10a.py disco), waits for «os2: arranque terminado» on COM2 with
# no failed load and no exception, as scripts/test-h10am.sh, and keeps its COM2
# in out/corridas/h10am/<date and time>/run<k>.log; the disk must keep its
# SHA-256. At the end it summarizes the runs with scripts/latencia_h7.py and
# scripts/reserva_h10a.py, without threshold. Exits with 0 if every run ended,
# has measures and left the disk unchanged.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba h10am solo existe en B (use: scripts/test-h10am.sh B [corridas])"
CORRIDAS=${2:-1}
[[ "$CORRIDAS" =~ ^[1-9][0-9]*$ ]] || die "corridas inválidas: $CORRIDAS"
IMAGEN=${3:-h10am}
case "$IMAGEN" in h10am|h10amd) ;; *) die "imagen inválida: $IMAGEN (use h10am o h10amd)" ;; esac

in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-$IMAGEN/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-$IMAGEN/os2sel4.iso; ejecute scripts/build.sh B $IMAGEN"
VM_DIR="$ROOT/out/B-$IMAGEN/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-$IMAGEN/serial.log"
COM1_LOG="$ROOT/out/B-$IMAGEN/com1.log"
CORRIDA="$ROOT/out/corridas/$IMAGEN/$(date +%Y-%m-%dT%H%M%S)"
BINARIOS="out/B-$IMAGEN/os2sel4.iso out/B-$IMAGEN/kernel.elf out/B-$IMAGEN/roottask.elf out/s0/CARGALAT.EXE out/s0/h10a/CARGAH10.EXE out/s0/h10a/H10AX.EXE"

# 0 done, 1 not yet, 2 failure.
comprobar() {
    if tr -d '\r' < "$LOG" |
        grep -aE 'os2: carga .* falla|os2: execpgm .* falla|monitor: (excepción|error interno|selector)|motivo=excepcion tipo=[1-9]' >/dev/null; then
        echo "error en COM2"
        return 2
    fi
    if tr -d '\r' < "$LOG" | grep -a 'os2: arranque terminado' >/dev/null; then
        echo "CARGALAT terminó"
        return 0
    fi
    echo "esperando CARGALAT"
    return 1
}

esperar() {
    local timeout=$1 start=$SECONDS salida rc
    while [ $((SECONDS - start)) -lt "$timeout" ]; do
        rc=0
        salida=$(comprobar) || rc=$?
        if [ "$rc" -eq 0 ]; then
            time_ok "$LOG" "$CONFIG" >&2 || return 1
            echo "test-h10am: $salida en $((SECONDS - start)) s"
            return 0
        fi
        if [ "$rc" -eq 2 ]; then
            echo "test-h10am: $salida" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-h10am: no terminó en $timeout s: $salida" >&2
    return 1
}

mkdir -p "$CORRIDA" "$ROOT/out/discos-h10a"
DISCO="$ROOT/out/discos-h10a/$IMAGEN-B.img"
echo "Fusion: $("$VMRUN" | grep -m1 'vmrun version')"
trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true' EXIT
rc=0
for k in $(seq 1 "$CORRIDAS"); do
    if "$VMRUN" -T fusion list | grep -qF "$VMX"; then
        "$VMRUN" -T fusion stop "$VMX" hard
    fi
    rm -rf "$VM_DIR"
    mkdir -p "$VM_DIR"
    rm -f "$LOG" "$COM1_LOG"
    python3 -I "$ROOT/scripts/h10a.py" disco "$DISCO" > "$CORRIDA/disco$k.txt"
    antes=$(shasum -a 256 "$DISCO" | cut -d' ' -f1)
    python3 -I "$ROOT/scripts/h9_imagen.py" vmdk "$DISCO" "$ROOT/out/discos-h10a/$IMAGEN-B.vmdk" > /dev/null
    sed -e "s|@ISO@|$ISO|" -e "s|@SERIAL_LOG@|$LOG|" -e "s|@COM1_LOG@|$COM1_LOG|" \
        "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$VMX"
    cat >> "$VMX" <<VMX

# Spec H10, H10a: raw disk image on the primary IDE channel, for this run only.
ide0:0.present = "TRUE"
ide0:0.deviceType = "disk"
ide0:0.fileName = "$ROOT/out/discos-h10a/$IMAGEN-B.vmdk"
ide0:0.startConnected = "TRUE"
VMX
    "$VMRUN" -T fusion start "$VMX" nogui
    touch "$LOG" "$COM1_LOG"
    r=0
    esperar 120 || r=$?
    "$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true
    # The image is read only after vmware-vmx has released the disk.
    for _ in $(seq 1 30); do
        "$VMRUN" -T fusion list | grep -qF "$VMX" || break
        sleep 1
    done
    despues=$(shasum -a 256 "$DISCO" | cut -d' ' -f1)
    if [ "$antes" != "$despues" ]; then
        echo "test-h10am: corrida $k: la imagen del disco cambió ($antes, $despues)"
        r=1
    fi
    tr -d '\r' < "$LOG" > "$CORRIDA/run$k.log"
    echo "test-h10am: corrida $k de $CORRIDAS: rc=$r"
    [ "$r" -eq 0 ] || rc=1
done
{
    echo "commit $(git -C "$ROOT" rev-parse HEAD)"
    echo "cambios sin commit:"
    git -C "$ROOT" status --short
} > "$CORRIDA/commit.txt"
(cd "$ROOT" && for f in $BINARIOS; do shasum -a 256 "$f"; done) > "$CORRIDA/sha256.txt"
python3 "$ROOT/scripts/latencia_h7.py" "$CORRIDA"/run*.log | tee "$CORRIDA/resumen.txt" || rc=1
python3 "$ROOT/scripts/reserva_h10a.py" "$CORRIDA"/run*.log | tee -a "$CORRIDA/resumen.txt" || rc=1
echo "rc=$rc" >> "$CORRIDA/resumen.txt"
echo "test-h10am: corridas guardadas en ${CORRIDA#"$ROOT"/}"
exit $rc
