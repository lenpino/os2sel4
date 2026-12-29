#!/usr/bin/env bash
# The native client of H10b (Spec H10, H10b; D-344, 7; D-101): one boot of
# the image h10bn over the disk of scripts/h10b.py, in A (QEMU) or B (VMware
# Fusion), then the checks of scripts/h10bn.py. Called by
# scripts/test-h10bn.sh.
#
# Usage: scripts/h10bn_correr.sh A|B
#
# The disk is built at the start of every run in out/discos-h10bn/ (the copy
# before the boot is kept). The run is kept in out/corridas/h10bn/<date and
# time>-<config>/: COM2 (serial.log), the lines of the client
# (manifiesto.txt), the checks (resumen.txt), the SHA-256 of the disk and the
# commit. In B, when a run of A of the same commit exists, the manifests of
# A and B are compared. Exits with 0 if the boot ended and every check
# passed.

set -euo pipefail
source "$(dirname "$0")/common.sh"

IMAGEN=h10bn
CONFIG=${1:-}
case "$CONFIG" in A|B) ;; *) die "uso: scripts/h10bn_correr.sh A|B" ;; esac
in_container && die "h10bn_correr.sh corre en macOS"
IMG="$ROOT/out/$CONFIG-$IMAGEN"
[ -f "$IMG/kernel.elf32" ] || die "falta out/$CONFIG-$IMAGEN; ejecute scripts/build.sh $CONFIG $IMAGEN"
DISCOS="$ROOT/out/discos-h10bn"
mkdir -p "$DISCOS"
DISCO="$DISCOS/$IMAGEN-$CONFIG.img"
ANTES="$DISCOS/$IMAGEN-$CONFIG-antes.img"
CORRIDA="$ROOT/out/corridas/$IMAGEN/$(date +%Y-%m-%dT%H%M%S)-$CONFIG"
mkdir -p "$CORRIDA"
LOG="$IMG/serial.log"
COM1_LOG="$IMG/com1.log"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
VMX="$IMG/vm/os2sel4.vmx"
COMPROBADOR="$ROOT/out/herramientas/comprobador"
FIN='^H10BN (OK|FALLA)'

sha() {
    echo "$(date +%Y-%m-%dT%H:%M:%S) $1 $(shasum -a 256 "$2" | cut -d' ' -f1) ${2#"$ROOT"/}" \
        >> "$CORRIDA/sha256-imagenes.txt"
}

esperar_fin() {
    local limite=$1 start=$SECONDS
    while [ $((SECONDS - start)) -lt "$limite" ]; do
        log_contiene "$FIN" "$LOG" && return 0
        sleep 1
    done
    return 1
}

# The host checker, built with the cc of macOS, as in scripts/h9c_correr.sh.
mkdir -p "$ROOT/out/herramientas"
cc -std=c11 -O2 -Wall -Wextra -Werror -o "$COMPROBADOR" "$ROOT/test/comprobador/principal.c" \
    "$ROOT/test/comprobador/comprobador.c"

rm -f "$DISCO" "$ANTES" "$DISCOS/$IMAGEN-$CONFIG.vmdk"
python3 -I "$ROOT/scripts/h10b.py" disco-nativo "$DISCO" > "$CORRIDA/disco.txt"
cp "$DISCO" "$ANTES"
sha antes "$DISCO"
rm -f "$LOG" "$COM1_LOG"
RC=0
if [ "$CONFIG" = A ]; then
    "${QEMU_X86:-$(brew --prefix qemu)/bin/qemu-system-x86_64}" --version | head -1 > "$CORRIDA/maquina.txt"
    QMP="$IMG/qmp.sock"
    "$ROOT/scripts/run-qemu.sh" --imagen "$IMAGEN" --qmp "$QMP" --disco "$DISCO" > "$CORRIDA/run-qemu.txt" 2>&1 &
    QPID=$!
    sleep 1
    esperar_fin 300 || { echo "$IMAGEN: el arranque no terminó en 300 s"; RC=1; }
    sleep 1
    python3 - "$QMP" <<'PY'
import json, socket, sys, time
s = socket.socket(socket.AF_UNIX)
s.connect(sys.argv[1])
s.recv(4096)
for orden in ("qmp_capabilities", "quit"):
    s.sendall(json.dumps({"execute": orden}).encode() + b"\n")
    time.sleep(0.3)
PY
    wait "$QPID" || RC=1
else
    [ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
    if "$VMRUN" -T fusion list | grep -qF "$VMX"; then
        "$VMRUN" -T fusion stop "$VMX" hard
    fi
    rm -rf "$IMG/vm"
    mkdir -p "$IMG/vm"
    python3 -I "$ROOT/scripts/h9_imagen.py" vmdk "$DISCO" "$DISCOS/$IMAGEN-$CONFIG.vmdk" > /dev/null
    sed -e "s|@ISO@|$IMG/os2sel4.iso|" -e "s|@SERIAL_LOG@|$LOG|" -e "s|@COM1_LOG@|$COM1_LOG|" \
        "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$VMX"
    cat >> "$VMX" <<VMX

# Spec H10, H10b: raw disk image on the primary IDE channel, for this run only.
ide0:0.present = "TRUE"
ide0:0.deviceType = "disk"
ide0:0.fileName = "$DISCOS/$IMAGEN-$CONFIG.vmdk"
ide0:0.startConnected = "TRUE"
VMX
    cp "$VMX" "$CORRIDA/os2sel4.vmx"
    echo "$("$VMRUN" | grep -m1 'vmrun version' || true)" > "$CORRIDA/maquina.txt"
    trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true' EXIT
    "$VMRUN" -T fusion start "$VMX" nogui
    touch "$LOG" "$COM1_LOG"
    esperar_fin 600 || { echo "$IMAGEN: el arranque no terminó en 600 s"; RC=1; }
    sleep 3
    "$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true
    trap - EXIT
    # The image is read only after vmware-vmx has released the disk.
    for _ in $(seq 1 30); do
        "$VMRUN" -T fusion list | grep -qF "$VMX" || break
        sleep 1
    done
fi
tr -d '\r' < "$LOG" > "$CORRIDA/serial.log"
sha despues "$DISCO"
grep -a '^H10BN ' "$CORRIDA/serial.log" | grep -avE '^H10BN (OK|FALLA)' > "$CORRIDA/manifiesto.txt" || true

RESUMEN="$CORRIDA/resumen.txt"
{
    echo "== $IMAGEN en $CONFIG"
    if grep -aq '^files: disco montado volumen=disk' "$CORRIDA/serial.log"; then
        echo "ok     $(grep -a -m1 '^files: disco montado' "$CORRIDA/serial.log")"
    else
        echo "FALLA  files no montó disk"
    fi
    if grep -aq 'estado no declarado' "$CORRIDA/serial.log"; then
        echo "FALLA  $(grep -a -m1 'estado no declarado' "$CORRIDA/serial.log")"
    else
        echo "ok     ningún estado no declarado en COM2"
    fi
    if grep -aq 'sin respuesta válida' "$CORRIDA/serial.log"; then
        echo "FALLA  $(grep -a -m1 'sin respuesta válida' "$CORRIDA/serial.log")"
    else
        echo "ok     ninguna respuesta inválida de un dueño en COM2"
    fi
    if grep -aq "^H10BN OK $CONFIG" "$CORRIDA/serial.log"; then
        echo "ok     H10BN OK $CONFIG"
    else
        echo "FALLA  falta «H10BN OK ${CONFIG}»: $(grep -a -m1 '^H10BN FALLA' "$CORRIDA/serial.log" || echo 'sin línea')"
    fi
    python3 -I "$ROOT/scripts/h10bn.py" comprobar --serial "$CORRIDA/manifiesto.txt" --antes "$ANTES" \
        --despues "$DISCO" --comprobador "$COMPROBADOR" || echo "rc=1"
    if [ "$CONFIG" = B ]; then
        COMMIT=$(git -C "$ROOT" rev-parse HEAD)
        OTRA=""
        for d in $(ls -d "$ROOT"/out/corridas/h10bn/*-A 2>/dev/null | sort -r); do
            if grep -q "^commit $COMMIT" "$d/commit.txt" 2>/dev/null && grep -q '^rc=0' "$d/rc.txt" 2>/dev/null; then
                OTRA=$d
                break
            fi
        done
        if [ -n "$OTRA" ]; then
            echo "== manifiestos de A (${OTRA#"$ROOT"/}) y B"
            python3 -I "$ROOT/scripts/h10bn.py" comparar "$OTRA/manifiesto.txt" "$CORRIDA/manifiesto.txt" || echo "rc=1"
        else
            echo "nota   no hay una corrida de A con rc=0 del mismo commit; A y B no se comparan"
        fi
    fi
} > "$RESUMEN"
grep -aqE '^(FALLA|rc=1)' "$RESUMEN" && RC=1
cat "$RESUMEN"

{
    echo "commit $(git -C "$ROOT" rev-parse HEAD)"
    echo "cambios sin commit:"
    git -C "$ROOT" status --short
} > "$CORRIDA/commit.txt"
(cd "$ROOT" && for f in "out/$CONFIG-$IMAGEN/kernel.elf32" "out/$CONFIG-$IMAGEN/roottask.elf" \
    $([ "$CONFIG" = B ] && echo "out/$CONFIG-$IMAGEN/os2sel4.iso"); do shasum -a 256 "$f"; done) > "$CORRIDA/sha256.txt"
echo "rc=$RC" > "$CORRIDA/rc.txt"
echo "$IMAGEN $CONFIG: corrida guardada en ${CORRIDA#"$ROOT"/} (rc=$RC)"
exit "$RC"
