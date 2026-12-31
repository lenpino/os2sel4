#!/usr/bin/env bash
# Test of the image h10k (Spec H10SH, section 7; B only): Ctrl+C from the PS/2
# keyboard of the VM during TYPE and at the question of DEL, with H10SH.EXE on
# COM1 and the FAT16 volume as E: (test/h10k/README.md). The keys come by the
# VNC server of the VM, on 127.0.0.1:5975 only (checked before any key;
# otherwise the VM is powered off and the run fails), and scripts/h10k.py
# checks COM1, COM2 and the disk.
#
# Usage: scripts/test-h10k.sh B
# Requires scripts/build.sh B h10k and the programs of scripts/s0-build.sh.
# Leaves the run in out/corridas/h10k/<date and time>-B/. Exits with 0 if every
# check passed. scripts/ci.sh does not run it.

set -euo pipefail
source "$(dirname "$0")/common.sh"

[ "${1:-}" = B ] || die "uso: scripts/test-h10k.sh B"
in_container && die "test-h10k.sh corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
IMG="$ROOT/out/B-h10k"
ISO="$IMG/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-h10k/os2sel4.iso; ejecute scripts/build.sh B h10k"
PORT=5975
CORRIDA="$ROOT/out/corridas/h10k/$(date +%Y-%m-%dT%H%M%S)-B"
DISCOS="$ROOT/out/discos-h10k"
DISCO="$DISCOS/h10k-B.img"
LOG="$IMG/serial.log"
COM1_LOG="$IMG/com1.log"
VMX="$IMG/vm/os2sel4.vmx"
COMPROBADOR="$ROOT/out/herramientas/comprobador"
mkdir -p "$CORRIDA" "$DISCOS" "$ROOT/out/herramientas"
RC=0

# The host checker, built with the cc of macOS (it includes nothing of lib/).
cc -std=c11 -O2 -Wall -Wextra -Werror -o "$COMPROBADOR" "$ROOT/test/comprobador/principal.c" \
    "$ROOT/test/comprobador/comprobador.c"
python3 -I "$ROOT/scripts/h10.py" cpio "$ROOT/out/build-B-h10k/test/h10k/cpio" > "$CORRIDA/cpio.txt" || RC=1
rm -f "$DISCOS"/h10k-B.img "$DISCOS"/h10k-B.vmdk
python3 -I "$ROOT/scripts/h10.py" disco "$DISCO" > "$CORRIDA/disco.txt"
echo "antes $(shasum -a 256 "$DISCO" | cut -d' ' -f1)" > "$CORRIDA/sha256-disco.txt"
if "$VMRUN" -T fusion list | grep -qF "$VMX"; then
    "$VMRUN" -T fusion stop "$VMX" hard
fi
rm -rf "$IMG/vm"
mkdir -p "$IMG/vm"
python3 -I "$ROOT/scripts/h9_imagen.py" vmdk "$DISCO" "$DISCOS/h10k-B.vmdk" > /dev/null
rm -f "$LOG" "$COM1_LOG"
sed -e "s|@ISO@|$ISO|" -e "s|@SERIAL_LOG@|$LOG|" -e "s|@COM1_LOG@|$COM1_LOG|" \
    "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$VMX"
cat >> "$VMX" <<VMX

# Spec H10SH, section 7: raw disk image on the primary IDE channel, and the VNC
# server of the VM on 127.0.0.1 (D-315), for this run only.
ide0:0.present = "TRUE"
ide0:0.deviceType = "disk"
ide0:0.fileName = "$DISCOS/h10k-B.vmdk"
ide0:0.startConnected = "TRUE"
RemoteDisplay.vnc.enabled = "TRUE"
RemoteDisplay.vnc.port = "$PORT"
RemoteDisplay.vnc.ip = "127.0.0.1"
VMX
cp "$VMX" "$CORRIDA/os2sel4.vmx"
echo "$("$VMRUN" | grep -m1 'vmrun version' || true)" > "$CORRIDA/maquina.txt"

# esperar REGEX SECONDS: a line of COM2. The limit only makes the run fail.
esperar() {
    local start=$SECONDS
    until log_contiene "$1" "$LOG"; do
        [ $((SECONDS - start)) -lt "$2" ] || return 1
        sleep 1
    done
}

trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true' EXIT
"$VMRUN" -T fusion start "$VMX" nogui
touch "$LOG" "$COM1_LOG"
TECLAS=FALLA
if ! esperar '^os2: exec H10SH\.EXE ' 180; then
    echo "h10k: H10SH.EXE no arrancó en 180 s"
elif ! { sleep 2; vnc_solo_local "$PORT" > "$CORRIDA/vnc-escucha.txt"; }; then
    echo "h10k: el VNC de la VM no escucha solo en 127.0.0.1:$PORT; no envío teclas"
elif python3 -I "$ROOT/scripts/h10k.py" teclas "$PORT" "$COM1_LOG" "$CORRIDA"; then
    TECLAS=ok
    esperar '^os2: fin pid=1 ' 60 || echo "h10k: sin el fin de H10SH.EXE en 60 s"
fi
[ "$TECLAS" = ok ] || RC=1
sleep 1
"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true
trap - EXIT
# The image is read only after vmware-vmx has released the disk.
for _ in $(seq 1 30); do
    "$VMRUN" -T fusion list | grep -qF "$VMX" || break
    sleep 1
done
cp "$COM1_LOG" "$CORRIDA/com1.log"
tr -d '\r' < "$LOG" > "$CORRIDA/serial.log"
echo "despues $(shasum -a 256 "$DISCO" | cut -d' ' -f1)" >> "$CORRIDA/sha256-disco.txt"
{
    echo "== h10k en B"
    cat "$CORRIDA/cpio.txt"
    echo "== teclas: $TECLAS"
    [ ! -f "$CORRIDA/teclas.txt" ] || sed 's/^/       /' "$CORRIDA/teclas.txt"
    if grep -aqE 'estado no declarado|^files: disco falla' "$CORRIDA/serial.log"; then
        echo "FALLA  $(grep -aE -m1 'estado no declarado|^files: disco falla' "$CORRIDA/serial.log")"
    else
        echo "ok     ningún estado no declarado ni falla del disco en COM2"
    fi
    python3 -I "$ROOT/scripts/h10k.py" comprobar "$CORRIDA/com1.log" "$CORRIDA/serial.log" "$DISCO" \
        --comprobador "$COMPROBADOR" || echo "rc=1"
} > "$CORRIDA/resumen.txt"
grep -aqE '^(FALLA|rc=1)' "$CORRIDA/resumen.txt" && RC=1
cat "$CORRIDA/resumen.txt"
{
    echo "commit $(git -C "$ROOT" rev-parse HEAD)"
    echo "cambios sin commit:"
    git -C "$ROOT" status --short
} > "$CORRIDA/commit.txt"
(cd "$ROOT" && shasum -a 256 out/B-h10k/kernel.elf32 out/B-h10k/roottask.elf out/B-h10k/os2sel4.iso \
    out/guest/H10SH.EXE) > "$CORRIDA/sha256.txt"
echo "rc=$RC" > "$CORRIDA/rc.txt"
echo "h10k B: corrida guardada en ${CORRIDA#"$ROOT"/} (rc=$RC)"
exit "$RC"
