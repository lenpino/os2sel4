#!/usr/bin/env bash
# Runs an image of H9c over a disk image (Spec H9, «H9c», R3; D-318,
# precision of 11 December 2026; D-333, 9; D-334). Called by
# scripts/test-h9c.sh and scripts/test-h9cn.sh.
#
# Usage: scripts/h9c_correr.sh IMAGEN CONFIG DISCO
#   IMAGEN  h9c (B only) or h9cn (A and B)
#   CONFIG  A: QEMU (scripts/run-qemu.sh --imagen IMAGEN --qmp --disco), the
#           image as master of the primary IDE channel; B: VMware Fusion,
#           nogui, with the disk in ide0:0 over the raw image (VMDK
#           monolithicFlat, as in H9a R3 and H9b R3).
#   DISCO   plantilla: the H9 template, two boots on the same disk (boot 1
#           writes, boot 2 reads back and writes nothing); w or x (h9c only):
#           disk W or X of scripts/h9c.py disco, one boot.
#
# The disk is built at the start of every run in out/discos-h9c/ and kept
# there after each boot (<image>-<config>-<disk>-tras<N>.img), so that the
# promoter can take an isolated copy of it for CHKDSK in ArcaOS. After each
# boot the host checks the image (scripts/h9c.py imagen: the host checker of
# test/comprobador/, built here with the cc of macOS, and the content of the
# written files against the manifest); after boot 2 the image must equal the
# image after boot 1 byte for byte. The run is kept in
# out/corridas/IMAGEN/<date and time>-CONFIG-DISCO/: COM2 and COM1 of each
# boot, the checks (resumen.txt), the SHA-256 of the images and the commit.
# Exits with 0 if every boot ended and every check passed.

set -euo pipefail
source "$(dirname "$0")/common.sh"

IMAGEN=${1:-}
CONFIG=${2:-}
MODO=${3:-}
case "$IMAGEN/$CONFIG/$MODO" in
    h9c/B/plantilla|h9c/B/w|h9c/B/x|h9cn/A/plantilla|h9cn/B/plantilla) ;;
    *) die "uso: scripts/h9c_correr.sh h9c B plantilla|w|x | h9cn A|B plantilla" ;;
esac
in_container && die "h9c_correr.sh corre en macOS"
IMG="$ROOT/out/$CONFIG-$IMAGEN"
[ -f "$IMG/kernel.elf32" ] || die "falta out/$CONFIG-$IMAGEN; ejecute scripts/build.sh $CONFIG $IMAGEN"
PLANTILLA="$ROOT/test/fixtures/h9/plantilla"
DISCOS="$ROOT/out/discos-h9c"
mkdir -p "$DISCOS"
BASE="$IMAGEN-$CONFIG-$MODO"
DISCO="$DISCOS/$BASE.img"
ANTES="$DISCOS/$BASE-antes.img"
CORRIDA="$ROOT/out/corridas/$IMAGEN/$(date +%Y-%m-%dT%H%M%S)-$CONFIG-$MODO"
mkdir -p "$CORRIDA"
LOG="$IMG/serial.log"
COM1_LOG="$IMG/com1.log"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
VMX="$IMG/vm/os2sel4.vmx"
COMPROBADOR="$ROOT/out/herramientas/comprobador"

if [ "$IMAGEN" = h9c ]; then
    FIN_LOG="$COM1_LOG"
    FIN='^H9CR3 fin lineas='
else
    FIN_LOG="$LOG"
    FIN='^H9CN (OK|FALLA)'
fi
ARRANQUES=1
[ "$MODO" = plantilla ] && ARRANQUES=2

sha() {
    echo "$(date +%Y-%m-%dT%H:%M:%S) $1 $(shasum -a 256 "$2" | cut -d' ' -f1) ${2#"$ROOT"/}" \
        >> "$CORRIDA/sha256-imagenes.txt"
}

esperar_fin() {
    local limite=$1 start=$SECONDS
    while [ $((SECONDS - start)) -lt "$limite" ]; do
        # Without a pipe into grep -q (BUG-015): COM1 lines end in CR LF, and «^» still matches.
        log_contiene "$FIN" "$FIN_LOG" && return 0
        sleep 1
    done
    return 1
}

# The host checker, built with the cc of macOS (it includes nothing of lib/).
mkdir -p "$ROOT/out/herramientas"
cc -std=c11 -O2 -Wall -Wextra -Werror -o "$COMPROBADOR" "$ROOT/test/comprobador/principal.c" \
    "$ROOT/test/comprobador/comprobador.c"

rm -f "$DISCOS/$BASE"*.img "$DISCOS/$BASE"*.vmdk
if [ "$MODO" = plantilla ]; then
    python3 -I "$ROOT/scripts/h9a_plantilla.py" reconstruir "$PLANTILLA" "$DISCO" > "$CORRIDA/reconstruccion.txt"
else
    python3 -I "$ROOT/scripts/h9c.py" disco "$MODO" "$PLANTILLA" "$DISCO" > "$CORRIDA/reconstruccion.txt"
fi
cp "$DISCO" "$ANTES"
sha antes "$DISCO"

if [ "$CONFIG" = B ]; then
    [ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
    if "$VMRUN" -T fusion list | grep -qF "$VMX"; then
        "$VMRUN" -T fusion stop "$VMX" hard
    fi
    rm -rf "$IMG/vm"
    mkdir -p "$IMG/vm"
    python3 -I "$ROOT/scripts/h9_imagen.py" vmdk "$DISCO" "$DISCOS/$BASE.vmdk" > /dev/null
    sed -e "s|@ISO@|$IMG/os2sel4.iso|" -e "s|@SERIAL_LOG@|$LOG|" -e "s|@COM1_LOG@|$COM1_LOG|" \
        "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$VMX"
    cat >> "$VMX" <<VMX

# Spec H9, «H9c», R3: raw disk image on the primary IDE channel, for this run only.
ide0:0.present = "TRUE"
ide0:0.deviceType = "disk"
ide0:0.fileName = "$DISCOS/$BASE.vmdk"
ide0:0.startConnected = "TRUE"
VMX
    cp "$VMX" "$CORRIDA/os2sel4.vmx"
    echo "$("$VMRUN" | grep -m1 'vmrun version' || true)" > "$CORRIDA/maquina.txt"
else
    "${QEMU_X86:-$(brew --prefix qemu)/bin/qemu-system-x86_64}" --version | head -1 > "$CORRIDA/maquina.txt"
fi

# One boot of the image over $DISCO; returns 1 if it did not end in time.
arrancar() {
    local rc=0
    rm -f "$LOG" "$COM1_LOG"
    if [ "$CONFIG" = A ]; then
        local qmp="$IMG/qmp.sock" qpid
        "$ROOT/scripts/run-qemu.sh" --imagen "$IMAGEN" --qmp "$qmp" --disco "$DISCO" > "$CORRIDA/run-qemu-$1.txt" 2>&1 &
        qpid=$!
        sleep 1
        esperar_fin 300 || { echo "$IMAGEN: el arranque $1 no terminó en 300 s"; rc=1; }
        sleep 1
        python3 - "$qmp" <<'PY'
import json, socket, sys, time
s = socket.socket(socket.AF_UNIX)
s.connect(sys.argv[1])
s.recv(4096)
for orden in ("qmp_capabilities", "quit"):
    s.sendall(json.dumps({"execute": orden}).encode() + b"\n")
    time.sleep(0.3)
PY
        wait "$qpid" || rc=1
    else
        trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true' EXIT
        "$VMRUN" -T fusion start "$VMX" nogui
        touch "$LOG" "$COM1_LOG"
        esperar_fin 600 || { echo "$IMAGEN: el arranque $1 no terminó en 600 s"; rc=1; }
        sleep 3
        "$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true
        trap - EXIT
        # The image is read only after vmware-vmx has released the disk.
        for _ in $(seq 1 30); do
            "$VMRUN" -T fusion list | grep -qF "$VMX" || break
            sleep 1
        done
    fi
    tr -d '\r' < "$LOG" > "$CORRIDA/serial-$1.log"
    tr -d '\r' < "$COM1_LOG" > "$CORRIDA/com1-$1.log"
    return $rc
}

RC=0
for N in $(seq 1 "$ARRANQUES"); do
    echo "== $IMAGEN $CONFIG $MODO: arranque $N"
    arrancar "$N" || RC=1
    cp "$DISCO" "$DISCOS/$BASE-tras$N.img"
    sha "despues-$N" "$DISCO"
    if [ "$IMAGEN" = h9c ]; then
        MANIF="$CORRIDA/com1-$N.log"
    else
        MANIF="$CORRIDA/serial-$N.log"
    fi
    RESUMEN="$CORRIDA/resumen-$N.txt"
    {
        echo "== $IMAGEN en $CONFIG, disco $MODO, arranque $N"
        if grep -aq '^files: disco montado volumen=disk' "$CORRIDA/serial-$N.log"; then
            echo "ok     $(grep -a -m1 '^files: disco montado' "$CORRIDA/serial-$N.log")"
        else
            echo "FALLA  files no montó disk: $(grep -a -m1 '^files: disco' "$CORRIDA/serial-$N.log" || echo 'sin línea')"
        fi
        if grep -aq 'estado no declarado' "$CORRIDA/serial-$N.log"; then
            echo "FALLA  $(grep -a -m1 'estado no declarado' "$CORRIDA/serial-$N.log")"
        else
            echo "ok     ningún estado no declarado en COM2"
        fi
        # Disk W: exactly the injected failure of case w.falla and the injected
        # lack of space of case w.tarde; elsewhere none.
        sin_espacio=$(grep -ac '^files: disco sin espacio inyectado' "$CORRIDA/serial-$N.log" || true)
        if [ "$sin_espacio" = "$([ "$MODO" = w ] && echo 1 || echo 0)" ]; then
            echo "ok     faltas de espacio inyectadas: $sin_espacio"
        else
            echo "FALLA  faltas de espacio inyectadas: $sin_espacio"
        fi
        fallas=$(grep -ac '^files: disco falla inyectada' "$CORRIDA/serial-$N.log" || true)
        otras=$(grep -a '^files: disco falla' "$CORRIDA/serial-$N.log" | grep -vc 'inyectada' || true)
        esperadas=0
        [ "$MODO" = w ] && esperadas=1
        if [ "$fallas" = "$esperadas" ] && { [ "$MODO" = w ] || [ "$otras" = 0 ]; }; then
            echo "ok     fallas del dispositivo inyectadas: $fallas (se esperaban $esperadas)"
        else
            echo "FALLA  fallas del dispositivo: $fallas inyectadas y $otras líneas «files: disco falla»; se esperaban $esperadas"
        fi
        if [ "$IMAGEN" = h9cn ]; then
            if grep -aq "^H9CN OK $CONFIG" "$CORRIDA/serial-$N.log"; then
                echo "ok     H9CN OK $CONFIG"
            else
                echo "FALLA  falta «H9CN OK ${CONFIG}»: $(grep -a -m1 '^H9CN FALLA' "$CORRIDA/serial-$N.log" || echo 'sin línea')"
            fi
            grep -a '^H9CN ' "$CORRIDA/serial-$N.log" > "$CORRIDA/manifiesto-$N.txt" || true
        else
            grep -aE '^H9C(R3)? ' "$CORRIDA/com1-$N.log" > "$CORRIDA/manifiesto-$N.txt" || true
        fi
        case "$MODO" in
            w) python3 -I "$ROOT/scripts/h9c.py" w "$MANIF" || echo "rc=1" ;;
            x) python3 -I "$ROOT/scripts/h9c.py" x "$MANIF" || echo "rc=1" ;;
        esac
        ARGS=(--modo "$MODO" --comprobador "$COMPROBADOR")
        [ "$MODO" = plantilla ] && [ "$N" = 1 ] && ARGS+=(--manifiesto "$MANIF")
        [ "$N" = 2 ] && ARGS+=(--igual "$DISCOS/$BASE-tras1.img")
        [ "$MODO" = x ] && ARGS+=(--igual "$ANTES")
        echo "== imagen tras el arranque $N (scripts/h9c.py imagen)"
        python3 -I "$ROOT/scripts/h9c.py" imagen "$DISCO" "${ARGS[@]}" || echo "rc=1"
    } > "$RESUMEN"
    grep -aqE '^(FALLA|rc=1)' "$RESUMEN" && RC=1
    cat "$RESUMEN"
done

if [ "$MODO" = plantilla ] && [ "$IMAGEN" = h9c ]; then
    {
        echo "== contraste de H9COS2.EXE en B con el oráculo de ArcaOS (scripts/h9c.py os2)"
        python3 -I "$ROOT/scripts/h9c.py" os2 --arranque1 "$CORRIDA/com1-1.log" --arranque2 "$CORRIDA/com1-2.log" \
            || echo "rc=1"
    } > "$CORRIDA/contraste.txt"
    grep -aqE '^(FALLA|rc=1)' "$CORRIDA/contraste.txt" && RC=1
    cat "$CORRIDA/contraste.txt"
elif [ "$MODO" = plantilla ]; then
    {
        echo "== contraste del cliente nativo con el oráculo tras el mapa (scripts/h9c.py nativo)"
        python3 -I "$ROOT/scripts/h9c.py" nativo --arranque1 "$CORRIDA/serial-1.log" \
            --arranque2 "$CORRIDA/serial-2.log" || echo "rc=1"
    } > "$CORRIDA/contraste.txt"
    grep -aqE '^(FALLA|rc=1)' "$CORRIDA/contraste.txt" && RC=1
    cat "$CORRIDA/contraste.txt"
fi

{
    echo "commit $(git -C "$ROOT" rev-parse HEAD)"
    echo "cambios sin commit:"
    git -C "$ROOT" status --short
} > "$CORRIDA/commit.txt"
(cd "$ROOT" && for f in "out/$CONFIG-$IMAGEN/kernel.elf32" "out/$CONFIG-$IMAGEN/roottask.elf" \
    $([ "$CONFIG" = B ] && echo "out/$CONFIG-$IMAGEN/os2sel4.iso"); do shasum -a 256 "$f"; done) > "$CORRIDA/sha256.txt"
# serial.log and com1.log of the image keep the last boot, as in the other tests.
echo "rc=$RC" > "$CORRIDA/rc.txt"
echo "$IMAGEN $CONFIG $MODO: corrida guardada en ${CORRIDA#"$ROOT"/} (rc=$RC)"
exit "$RC"
