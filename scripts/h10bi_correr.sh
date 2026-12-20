#!/usr/bin/env bash
# The integrated test of H10b in os2sel4 (Spec H10, H10b; D-344, 7; B only):
# two boots of the image h10bi over one disk whose subdirectories ArcaOS
# prepared, then the checks of scripts/h10bi.py comprobar in the container.
# Called by scripts/test-h10bi.sh.
#
# Usage: scripts/h10bi_correr.sh B ORIGEN
#
# ORIGEN is the image that the ArcaOS session prepared (or, to try the image
# before the session, the one of «scripts/h10bi.py simular»). It is copied to
# out/discos-h10bi/h10bi-B.img, never written. Boot 1 creates and modifies
# files and runs a program through a relative path; boot 2, a new boot of
# the same image over the same disk, reads them back. The run is kept in
# out/corridas/h10bi/<date and time>-B/: COM2 and COM1 of each boot
# (serial-1.log, com1-1.log, serial-2.log, com1-2.log), the checks
# (resumen.txt), the SHA-256 of the disk before, between and after the boots,
# and the commit. The disk after boot 2 stays in out/discos-h10bi/ with its
# VMDK descriptor, for CHKDSK in ArcaOS. Exits with 0 if both boots ended and
# every check passed.

set -euo pipefail
source "$(dirname "$0")/common.sh"

IMAGEN=h10bi
CONFIG=${1:-}
ORIGEN=${2:-}
[ "$CONFIG" = B ] && [ -f "$ORIGEN" ] || die "uso: scripts/h10bi_correr.sh B ORIGEN"
in_container && die "h10bi_correr.sh corre en macOS"
IMG="$ROOT/out/$CONFIG-$IMAGEN"
[ -f "$IMG/kernel.elf32" ] || die "falta out/$CONFIG-$IMAGEN; ejecute scripts/build.sh $CONFIG $IMAGEN"
DISCOS="$ROOT/out/discos-h10bi"
mkdir -p "$DISCOS"
DISCO="$DISCOS/$IMAGEN-$CONFIG.img"
CORRIDA="$ROOT/out/corridas/$IMAGEN/$(date +%Y-%m-%dT%H%M%S)-$CONFIG"
mkdir -p "$CORRIDA"
LOG="$IMG/serial.log"
COM1_LOG="$IMG/com1.log"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
VMX="$IMG/vm/os2sel4.vmx"
FIN='^S0 H10BI\.fin arranque='

sha() {
    local evento=$1 archivo=$2
    echo "$(date +%Y-%m-%dT%H:%M:%S) $evento $(shasum -a 256 "$archivo" | cut -d' ' -f1) ${archivo#"$ROOT"/}" \
        >> "$CORRIDA/sha256-imagenes.txt"
}

esperar_fin() {
    local limite=$1 start=$SECONDS
    while [ $((SECONDS - start)) -lt "$limite" ]; do
        # Without a pipe into grep -q (BUG-015): COM1 lines end in CR LF, and «^» still matches.
        log_contiene "$FIN" "$COM1_LOG" && return 0
        sleep 1
    done
    return 1
}

detener() {
    "$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true
    # The image is read only after vmware-vmx has released the disk.
    for _ in $(seq 1 30); do
        "$VMRUN" -T fusion list | grep -qF "$VMX" || break
        sleep 1
    done
}

# One boot: n is 1 or 2.
arrancar() {
    local n=$1
    rm -f "$LOG" "$COM1_LOG"
    rm -rf "$IMG/vm"
    mkdir -p "$IMG/vm"
    python3 -I "$ROOT/scripts/h9_imagen.py" vmdk "$DISCO" "$DISCOS/$IMAGEN-B.vmdk" > /dev/null
    sed -e "s|@ISO@|$IMG/os2sel4.iso|" -e "s|@SERIAL_LOG@|$LOG|" -e "s|@COM1_LOG@|$COM1_LOG|" \
        "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$VMX"
    cat >> "$VMX" <<VMX

# Spec H10, H10b: raw disk image on the primary IDE channel, for this run only.
ide0:0.present = "TRUE"
ide0:0.deviceType = "disk"
ide0:0.fileName = "$DISCOS/$IMAGEN-B.vmdk"
ide0:0.startConnected = "TRUE"
VMX
    cp "$VMX" "$CORRIDA/os2sel4-$n.vmx"
    trap detener EXIT
    "$VMRUN" -T fusion start "$VMX" nogui
    touch "$LOG" "$COM1_LOG"
    esperar_fin 300 || { echo "$IMAGEN: el arranque $n no terminó en 300 s"; RC=1; }
    sleep 3
    detener
    trap - EXIT
    tr -d '\r' < "$LOG" > "$CORRIDA/serial-$n.log"
    tr -d '\r' < "$COM1_LOG" > "$CORRIDA/com1-$n.log"
    sha "despues-$n" "$DISCO"
}

[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
if "$VMRUN" -T fusion list | grep -qF "$VMX"; then
    "$VMRUN" -T fusion stop "$VMX" hard
fi
cp "$ORIGEN" "$DISCO"
sha origen "$ORIGEN"
sha antes "$DISCO"
echo "$("$VMRUN" | grep -m1 'vmrun version' || true)" > "$CORRIDA/maquina.txt"
RC=0
arrancar 1
arrancar 2
python3 -I "$ROOT/scripts/h9_imagen.py" vmdk "$DISCO" "$DISCOS/$IMAGEN-B.vmdk" > /dev/null

RESUMEN="$CORRIDA/resumen.txt"
REL=${CORRIDA#"$ROOT"/}
{
    echo "== $IMAGEN en $CONFIG"
    for n in 1 2; do
        if grep -aq '^files: disco montado volumen=disk' "$CORRIDA/serial-$n.log"; then
            echo "ok     arranque $n: $(grep -a -m1 '^files: disco montado' "$CORRIDA/serial-$n.log")"
        else
            echo "FALLA  arranque $n: files no montó disk"
        fi
        if grep -aq 'estado no declarado' "$CORRIDA/serial-$n.log"; then
            echo "FALLA  arranque $n: $(grep -a -m1 'estado no declarado' "$CORRIDA/serial-$n.log")"
        else
            echo "ok     arranque $n: ningún estado no declarado en COM2"
        fi
    done
    container_run bash -c "make -s -C test/comprobador all >/dev/null && python3 -I scripts/h10bi.py comprobar \
        --arranque1 $REL/com1-1.log --arranque2 $REL/com1-2.log --imagen ${DISCO#"$ROOT"/} \
        --comprobador out/test-comprobador/comprobador" || echo "rc=1"
} > "$RESUMEN"
grep -aqE '^(FALLA|rc=1)' "$RESUMEN" && RC=1
cat "$RESUMEN"

{
    echo "commit $(git -C "$ROOT" rev-parse HEAD)"
    echo "cambios sin commit:"
    git -C "$ROOT" status --short
} > "$CORRIDA/commit.txt"
(cd "$ROOT" && for f in "out/$CONFIG-$IMAGEN/kernel.elf32" "out/$CONFIG-$IMAGEN/roottask.elf" \
    "out/$CONFIG-$IMAGEN/os2sel4.iso"; do shasum -a 256 "$f"; done) > "$CORRIDA/sha256.txt"
echo "rc=$RC" > "$CORRIDA/rc.txt"
echo "$IMAGEN: corrida guardada en $REL (rc=$RC); disco en ${DISCO#"$ROOT"/}"
exit "$RC"
