#!/usr/bin/env bash
# One run of the OS/2 image h10a over its disk (Spec H10, H10a; D-343, 8; B
# only). Called by scripts/test-h10a.sh.
#
# Usage: scripts/h10a_correr.sh B
#
# The disk image is built from test/fixtures/h9/plantilla/ and the programs
# of out/s0/ (scripts/h10a.py disco) in out/discos-h10a/ at the start of
# every run; after the run it must keep its SHA-256: H10a only reads the
# disk. The run goes, as in scripts/h9b_correr.sh, in VMware Fusion with the
# disk in ide0:0, and is kept in out/corridas/h10a/<date and time>-B/: COM2
# (serial.log), COM1 (com1.log), the manifest (manifiesto.txt), the checks of
# scripts/h10a_comprobar.py (resumen.txt), the SHA-256 of the images and the
# commit. Exits with 0 if the run ended, the disk did not change and every
# check passed.

set -euo pipefail
source "$(dirname "$0")/common.sh"

IMAGEN=h10a
CONFIG=${1:-}
[ "$CONFIG" = B ] || die "uso: scripts/h10a_correr.sh B"
in_container && die "h10a_correr.sh corre en macOS"
IMG="$ROOT/out/$CONFIG-$IMAGEN"
[ -f "$IMG/kernel.elf32" ] || die "falta out/$CONFIG-$IMAGEN; ejecute scripts/build.sh $CONFIG $IMAGEN"
DISCOS="$ROOT/out/discos-h10a"
mkdir -p "$DISCOS"
DISCO="$DISCOS/$IMAGEN-$CONFIG.img"
CORRIDA="$ROOT/out/corridas/$IMAGEN/$(date +%Y-%m-%dT%H%M%S)-$CONFIG"
mkdir -p "$CORRIDA"
LOG="$IMG/serial.log"
COM1_LOG="$IMG/com1.log"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
VMX="$IMG/vm/os2sel4.vmx"

FIN_LOG="$COM1_LOG"
FIN='^S0 H10A\.fin ok='

sha() {
    local evento=$1 archivo=$2
    echo "$(date +%Y-%m-%dT%H:%M:%S) $evento $(shasum -a 256 "$archivo" | cut -d' ' -f1) ${archivo#"$ROOT"/}" \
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

python3 -I "$ROOT/scripts/h10a.py" disco "$DISCO" > "$CORRIDA/disco.txt"
ESPERADO=$(shasum -a 256 "$DISCO" | cut -d' ' -f1)
sha antes "$DISCO"

RC=0
rm -f "$LOG" "$COM1_LOG"
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
if "$VMRUN" -T fusion list | grep -qF "$VMX"; then
    "$VMRUN" -T fusion stop "$VMX" hard
fi
rm -rf "$IMG/vm"
mkdir -p "$IMG/vm"
python3 -I "$ROOT/scripts/h9_imagen.py" vmdk "$DISCO" "$DISCOS/$IMAGEN-B.vmdk" > /dev/null
sed -e "s|@ISO@|$IMG/os2sel4.iso|" -e "s|@SERIAL_LOG@|$LOG|" -e "s|@COM1_LOG@|$COM1_LOG|" \
    "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$VMX"
cat >> "$VMX" <<VMX

# Spec H10, H10a: raw disk image on the primary IDE channel, for this run only.
ide0:0.present = "TRUE"
ide0:0.deviceType = "disk"
ide0:0.fileName = "$DISCOS/$IMAGEN-B.vmdk"
ide0:0.startConnected = "TRUE"
VMX
cp "$VMX" "$CORRIDA/os2sel4.vmx"
echo "$("$VMRUN" | grep -m1 'vmrun version' || true)" > "$CORRIDA/maquina.txt"
trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true' EXIT
"$VMRUN" -T fusion start "$VMX" nogui
touch "$LOG" "$COM1_LOG"
esperar_fin 300 || { echo "$IMAGEN: la corrida no terminó en 300 s"; RC=1; }
sleep 3
"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true
trap - EXIT
# The image is read only after vmware-vmx has released the disk.
for _ in $(seq 1 30); do
    "$VMRUN" -T fusion list | grep -qF "$VMX" || break
    sleep 1
done
tr -d '\r' < "$LOG" > "$CORRIDA/serial.log"
tr -d '\r' < "$COM1_LOG" > "$CORRIDA/com1.log"
sha despues "$DISCO"

RESUMEN="$CORRIDA/resumen.txt"
{
    echo "== $IMAGEN en $CONFIG"
    obtenido=$(shasum -a 256 "$DISCO" | cut -d' ' -f1)
    if [ "$obtenido" = "$ESPERADO" ]; then
        echo "ok     la imagen del disco no cambió ($ESPERADO)"
    else
        echo "FALLA  la imagen del disco cambió: $obtenido, se esperaba $ESPERADO"
    fi
    if grep -aq '^files: disco montado volumen=disk' "$CORRIDA/serial.log"; then
        echo "ok     $(grep -a -m1 '^files: disco montado' "$CORRIDA/serial.log")"
    else
        echo "FALLA  files no montó disk: $(grep -a -m1 '^files: disco' "$CORRIDA/serial.log" || echo 'sin línea')"
    fi
    if grep -aq 'estado no declarado' "$CORRIDA/serial.log"; then
        echo "FALLA  $(grep -a -m1 'estado no declarado' "$CORRIDA/serial.log")"
    else
        echo "ok     ningún estado no declarado en COM2"
    fi
    grep -a '^S0 H10A' "$CORRIDA/com1.log" > "$CORRIDA/manifiesto.txt" || true
    python3 -I "$ROOT/scripts/h10a_comprobar.py" "$CORRIDA/manifiesto.txt" "$CORRIDA/serial.log" || echo "rc=1"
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
echo "$IMAGEN: corrida guardada en ${CORRIDA#"$ROOT"/} (rc=$RC)"
exit "$RC"
