#!/usr/bin/env bash
# Integration test of the h7b image (Spec H7b, R1; B only): the exceptions of
# the guest DOSCALLS.DLL (test/h7b/README.md).
#
# Usage: scripts/test-h7b.sh B
#   B   macOS, VMware Fusion with the S1 mechanism (serial logs); 120 s limit.
#
# Requires the image of scripts/build.sh B h7b. Waits for «S0 XCLANZA.fin» on
# COM1 and «os2: arranque terminado» on COM2, with no line «os2: carga» that
# fails, no exception or internal error of the monitor and no end of kind 3
# or above (the ends of R1 are «motivo=xcpt» or «motivo=exit»). Then:
#   - compares the runs of EXCEPCIONES.EXE on COM1, in the order of
#     XCLANZA, with the ArcaOS references test/fixtures/s0/EXCEPCIONES-<V>.txt
#     (scripts/s0-compare.py --ocurrencia, rules of
#     test/s0/excepciones/reglas.txt): the dual comparison of R1;
#   - checks with scripts/h7b_comprobar.py the RESULTCODES that XCLANZA writes,
#     the cases of XCPRUEBA and the lines of COM2, against expectations derived
#     from the constants of bsexcpt.h and of the IDL.
# Exits with 0 if all pass. Every run is kept in out/corridas/h7b/<date and
# time>/ (COM1, COM2, comparison, commit and SHA-256 of the binaries).

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba h7b solo existe en B (use: scripts/test-h7b.sh B)"

in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-h7b/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-h7b/os2sel4.iso; ejecute scripts/build.sh B h7b"
VM_DIR="$ROOT/out/B-h7b/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-h7b/serial.log"
COM1_LOG="$ROOT/out/B-h7b/com1.log"
FIX="$ROOT/test/fixtures/s0"
# The variants of EXCEPCIONES in the order of XCLANZA (test/h7b/xclanza.c): occurrence n is the nth.
VARIANTES="CADENA QUITAR_MEDIO DESENROLLAR UNWIND0 NOCONT DESORDEN DIRECTO_USR
           BUSCAR CONTINUAR PILA ANIDADA LEER0 RESERVADO SOLOLECTURA SEL_LIBRE SEL_RESERVADO SEL_GDT
           SEL_LIMITE SEL_SOLOLECTURA DIVISION ILEGAL PRIVILEGIADA NOCONT_HIJO
           DIRECTO PADRE INT3 DOSEXIT DOSEXIT_HILO RETORNO DESENR_AUSENTE"   # R2: the faults of the hardware; R3: the last seven

# 0 done, 1 not yet, 2 failure.
comprobar() {
    # Spec H7b, R2: «monitor: selector» (D-21) is expected for the variants SEL_*; a delivered fault is not an error.
    # «monitor: excepción de puntero» is expected for VIOKBDP (R2).
    if grep -aqE 'os2: carga .* falla|monitor: (excepción tipo|error interno)|motivo=excepcion tipo=([3-9]|[1-9][0-9])|bloque invalido' "$LOG"; then
        echo "error en COM2"
        return 2
    fi
    if grep -aq '^S0 XCLANZA\.fin ok=1' "$COM1_LOG" && grep -aq 'os2: arranque terminado' "$LOG"; then
        echo "XCLANZA terminó"
        return 0
    fi
    echo "esperando XCLANZA"
    return 1
}

esperar() {
    local timeout=$1 start=$SECONDS salida rc n v
    while [ $((SECONDS - start)) -lt "$timeout" ]; do
        rc=0
        salida=$(comprobar) || rc=$?
        if [ "$rc" -eq 0 ]; then
            time_ok "$LOG" "$CONFIG" >&2 || return 1
            n=0
            for v in $VARIANTES; do
                n=$((n + 1))
                python3 "$ROOT/scripts/s0-compare.py" --ocurrencia "$n" "$FIX/EXCEPCIONES-$v.txt" "$COM1_LOG" 2>&1 |
                    tee -a "$COMPARACION" >&2 || return 1
            done
            # Spec H7b, R4: the three runs of SENALES, in the order of XCLANZA (D-304).
            n=0
            for v in SENALES-PNULO0 SENALES-PNULO1 SENALES; do
                n=$((n + 1))
                python3 "$ROOT/scripts/s0-compare.py" --ocurrencia "$n" "$FIX/$v.txt" "$COM1_LOG" 2>&1 |
                    tee -a "$COMPARACION" >&2 || return 1
            done
            python3 "$ROOT/scripts/h7b_comprobar.py" "$COM1_LOG" "$LOG" "$CORRIDA" 2>&1 | tee -a "$COMPARACION" >&2 || return 1
            # Spec H7b, R2: VIOKBDP, the dual PUNTERO, against ArcaOS (rules [PUNTERO] of test/s0/viokbd/reglas.txt).
            [ -f "$CORRIDA/VIOKBDP.TXT" ] || { echo "test-h7b: files no volcó VIOKBDP.TXT" >&2; return 1; }
            python3 "$ROOT/scripts/s0-compare.py" "$FIX/VIOKBD-PUNTERO.txt" "$CORRIDA/VIOKBDP.TXT" 2>&1 |
                tee -a "$COMPARACION" >&2 || return 1
            echo "test-h7b: $salida; las variantes de EXCEPCIONES, SENALES y VIOKBDP coinciden con ArcaOS y las pruebas propias pasan, en $((SECONDS - start)) s"
            return 0
        fi
        if [ "$rc" -eq 2 ]; then
            conservar_intento "$salida" "$LOG" "$COM1_LOG" | sed "s/^/test-h7b: /" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-h7b: no aparecieron las líneas esperadas en $timeout s: $salida" >&2
    return 1
}

# Keeps the run (decision of 29 November 2026): COM1, COM2, the result of
# the comparison, the commit and the SHA-256 of the binaries used, in a
# dated folder outside out/B-h7b, which every build of h7b deletes.
CORRIDA="$ROOT/out/corridas/h7b/$(date +%Y-%m-%dT%H%M%S)"
mkdir -p "$CORRIDA"
COMPARACION="$CORRIDA/comparacion.txt"
: > "$COMPARACION"
BINARIOS="out/B-h7b/os2sel4.iso out/B-h7b/kernel.elf out/B-h7b/roottask.elf out/guest/DOSCALLS.DLL out/s0/EXCEPCIONES.EXE out/s0/XCLANZA.EXE out/s0/XCPRUEBA.EXE out/s0/XCTERM.EXE out/s0/XCTERMD.DLL out/s0/ESINIT.EXE out/s0/ESINI.DLL out/s0/SENALES.EXE out/s0/SENALESP.EXE out/s0/VIOKBDP.EXE"

guardar_corrida() {
    local rc=$1 f
    cp "$LOG" "$CORRIDA/serial.log"
    cp "$COM1_LOG" "$CORRIDA/com1.log"
    {
        echo "commit $(git -C "$ROOT" rev-parse HEAD)"
        echo "cambios sin commit:"
        git -C "$ROOT" status --short
    } > "$CORRIDA/commit.txt"
    (cd "$ROOT" && for f in $BINARIOS; do shasum -a 256 "$f"; done) > "$CORRIDA/sha256.txt"
    echo "rc=$rc" >> "$COMPARACION"
    echo "test-h7b: corrida guardada en ${CORRIDA#"$ROOT"/}"
}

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
esperar 120 || rc=$?
echo "== COM2 (serial.log)"
tr -d '\r' < "$LOG" | grep -av '^\s*$'
echo "== COM1 (com1.log)"
tr -d '\r' < "$COM1_LOG" | grep -av '^\s*$'
guardar_corrida "$rc"
exit $rc
