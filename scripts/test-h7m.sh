#!/usr/bin/env bash
# Latency of the load of a child in the loop of the OS/2 server (Spec H7, R2;
# D-201, D-286, D-289, 5; B only): the image h7m with CARGALAT
# (test/h7m/README.md).
#
# Usage: scripts/test-h7m.sh B [RUNS]
#   B      macOS, VMware Fusion with the S1 mechanism (serial logs); 120 s
#          limit per run.
#   RUNS   boots of the image, 1 by default; each one makes 30 loads.
#
# Requires the image of scripts/build.sh B h7m. Every run waits for
# «os2: arranque terminado» on COM2 and no line «os2: carga» that fails, no
# exception (tipo 1 and above) and no exception of the monitor, and keeps its
# COM2 in out/corridas/h7m/<date and time>/run<k>.log. At the end, it
# summarizes all the runs with scripts/latencia_h7.py, each boot apart (no
# threshold), and keeps the summary, the commit and the SHA-256 of the
# binaries in the same folder. Exits with 0 if every run ended and has measures.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba h7m solo existe en B (use: scripts/test-h7m.sh B [corridas])"
CORRIDAS=${2:-1}
[[ "$CORRIDAS" =~ ^[1-9][0-9]*$ ]] || die "corridas inválidas: $CORRIDAS"

in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-h7m/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-h7m/os2sel4.iso; ejecute scripts/build.sh B h7m"
VM_DIR="$ROOT/out/B-h7m/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-h7m/serial.log"
COM1_LOG="$ROOT/out/B-h7m/com1.log"
CORRIDA="$ROOT/out/corridas/h7m/$(date +%Y-%m-%dT%H%M%S)"
BINARIOS="out/B-h7m/os2sel4.iso out/B-h7m/kernel.elf out/B-h7m/roottask.elf out/s0/CARGALAT.EXE"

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
            echo "test-h7m: $salida en $((SECONDS - start)) s"
            return 0
        fi
        if [ "$rc" -eq 2 ]; then
            echo "test-h7m: $salida" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-h7m: no terminó en $timeout s: $salida" >&2
    return 1
}

mkdir -p "$CORRIDA"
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
    sed -e "s|@ISO@|$ISO|" -e "s|@SERIAL_LOG@|$LOG|" -e "s|@COM1_LOG@|$COM1_LOG|" \
        "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$VMX"
    "$VMRUN" -T fusion start "$VMX" nogui
    touch "$LOG" "$COM1_LOG"
    r=0
    esperar 120 || r=$?
    "$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true
    tr -d '\r' < "$LOG" > "$CORRIDA/run$k.log"
    echo "test-h7m: corrida $k de $CORRIDAS: rc=$r"
    [ "$r" -eq 0 ] || rc=1
done
{
    echo "commit $(git -C "$ROOT" rev-parse HEAD)"
    echo "cambios sin commit:"
    git -C "$ROOT" status --short
} > "$CORRIDA/commit.txt"
(cd "$ROOT" && for f in $BINARIOS; do shasum -a 256 "$f"; done) > "$CORRIDA/sha256.txt"
python3 "$ROOT/scripts/latencia_h7.py" "$CORRIDA"/run*.log | tee "$CORRIDA/resumen.txt" || rc=1
echo "rc=$rc" >> "$CORRIDA/resumen.txt"
echo "test-h7m: corridas guardadas en ${CORRIDA#"$ROOT"/}"
exit $rc
