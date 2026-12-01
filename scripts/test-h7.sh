#!/usr/bin/env bash
# Integration test of the h7 image (Spec H7, R1 and R2; D-280 to D-283,
# D-286 to D-296; B only): the dual probes ABREEXE.EXE, HIJOS.EXE, since R3,
# HERENCIA.EXE, since R4, PIPES.EXE and, since R5, LANZA.EXE (test/h7/README.md).
#
# Usage: scripts/test-h7.sh B
#   B   macOS, VMware Fusion with the S1 mechanism (serial logs); 120 s limit.
#
# Requires the image of scripts/build.sh B h7. Waits for «os2: arranque
# terminado» on COM2 with lines of ABREEXE, HIJOS, HERENCIA and PIPES (the last
# line of the last two) on COM1, and no line
# «os2: carga» that fails, no internal or protocol end (tipo 3 and above),
# no invalid block of DosExecPgm and no exception of the monitor. Since R2,
# the children of HIJOS end with exceptions of the program on purpose (tipo
# 1 and 2: cases acceso and division). Then compares COM1 with the ArcaOS
# references test/fixtures/s0/ABREEXE.txt, HIJOS.txt, HERENCIA.txt and PIPES.txt (scripts/s0-compare.py,
# rules of test/s0/<probe>/reglas.txt), and runs test_volumenes of
# test/files in the container on the CPIO of this image: the invariant of
# D-280 (2). Exits with 0 if both pass. Every run is kept in
# out/corridas/h7/<date and time>/ (COM1, COM2, comparison, commit and
# SHA-256 of the binaries).

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba h7 solo existe en B (use: scripts/test-h7.sh B)"

in_container && die "la configuración B corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
ISO="$ROOT/out/B-h7/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-h7/os2sel4.iso; ejecute scripts/build.sh B h7"
VM_DIR="$ROOT/out/B-h7/vm"
VMX="$VM_DIR/os2sel4.vmx"
LOG="$ROOT/out/B-h7/serial.log"
COM1_LOG="$ROOT/out/B-h7/com1.log"
REFERENCIAS="$ROOT/test/fixtures/s0/ABREEXE.txt $ROOT/test/fixtures/s0/HIJOS.txt $ROOT/test/fixtures/s0/HERENCIA.txt $ROOT/test/fixtures/s0/PIPES.txt $ROOT/test/fixtures/s0/LANZA.txt"

# 0 done, 1 not yet, 2 failure.
comprobar() {
    if grep -aqE 'os2: carga .* falla|monitor: (excepción|error interno|selector)|motivo=excepcion tipo=([3-9]|[1-9][0-9])|bloque invalido' "$LOG"; then
        echo "error en COM2"
        return 2
    fi
    # grep reads the files itself: with pipefail, «tr | grep -q» fails when grep
    # stops at the first match and tr gets SIGPIPE on a COM1 larger than the pipe
    # buffer (since R3). The anchored patterns do not need the CR removed.
    if grep -aq '^S0 ABREEXE\.' "$COM1_LOG" && grep -aq '^S0 HIJOS\.' "$COM1_LOG" &&
        grep -aq '^S0 HERENCIA\.dup_limite max_final' "$COM1_LOG" &&
        grep -aq '^S0 PIPES\.cap_65534 capacidad' "$COM1_LOG" &&
        grep -aq '^S0 LANZA\.wtouch cerrar_r' "$COM1_LOG" &&
        grep -aq 'os2: arranque terminado' "$LOG"; then
        echo "ABREEXE, HIJOS, HERENCIA, PIPES y LANZA terminaron"
        return 0
    fi
    echo "esperando ABREEXE, HIJOS, HERENCIA, PIPES y LANZA"
    return 1
}

esperar() {
    local timeout=$1 start=$SECONDS salida rc
    while [ $((SECONDS - start)) -lt "$timeout" ]; do
        rc=0
        salida=$(comprobar) || rc=$?
        if [ "$rc" -eq 0 ]; then
            time_ok "$LOG" "$CONFIG" >&2 || return 1
            for ref in $REFERENCIAS; do
                if [ ! -f "$ref" ]; then
                    echo "test-h7: $salida en $((SECONDS - start)) s; falta la referencia $ref" >&2
                    return 3
                fi
                python3 "$ROOT/scripts/s0-compare.py" "$ref" "$COM1_LOG" 2>&1 |
                    tee -a "$COMPARACION" >&2 || return 1
            done
            echo "test-h7: $salida y coinciden con las referencias, en $((SECONDS - start)) s"
            return 0
        fi
        if [ "$rc" -eq 2 ]; then
            conservar_intento "$salida" "$LOG" "$COM1_LOG" | sed "s/^/test-h7: /" >&2
            return 1
        fi
        sleep 1
    done
    echo "test-h7: no aparecieron las líneas esperadas en $timeout s: $salida" >&2
    return 1
}

# Keeps the run (decision of 29 November 2026): COM1, COM2, the result of
# the comparison, the commit and the SHA-256 of the binaries used, in a
# dated folder outside out/B-h7, which every build of h7 deletes.
CORRIDA="$ROOT/out/corridas/h7/$(date +%Y-%m-%dT%H%M%S)"
mkdir -p "$CORRIDA"
COMPARACION="$CORRIDA/comparacion.txt"
: > "$COMPARACION"
BINARIOS="out/B-h7/os2sel4.iso out/B-h7/kernel.elf out/B-h7/roottask.elf out/s0/ABREEXE.EXE out/s0/HIJOS.EXE out/s0/sub/HIJOSP.EXE out/s0/HERENCIA.EXE out/s0/PIPES.EXE out/s0/LANZA.EXE out/s0/sub/WDUMP.EXE out/s0/sub/EXE2BIN.EXE out/s0/sub/WTOUCH.EXE"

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
    echo "test-h7: corrida guardada en ${CORRIDA#"$ROOT"/}"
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
if [ "$rc" -eq 0 ]; then
    echo "== invariante de D-280 (2) sobre el CPIO de la imagen"
    CPIO="out/build-B-h7/test/h7/archive.archive.o.cpio"
    [ -f "$ROOT/$CPIO" ] || die "falta $CPIO"
    container_run make -s -C test/files OUT=/os2sel4/out/test-files-h7 CPIO="/os2sel4/$CPIO" run || rc=1
fi
guardar_corrida "$rc"
exit $rc
