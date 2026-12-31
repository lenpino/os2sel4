#!/usr/bin/env bash
# One run of the image h10t over its disk (Spec H10, H10e, sections 3 and 4;
# D-350; B only): two boots on the same disk, and a
# third one on a full disk (Spec H10SH, 5). Called by scripts/test-h10t.sh.
#
# Usage: scripts/h10t_correr.sh B
#
# The disk is built from test/fixtures/h9/plantilla/ (scripts/h10t.py disco)
# in out/discos-h10t/ at the start of every run, and kept after each boot
# (h10t-B-tras<N>.img). Boot 1 runs the sessions S1, S2 and S4, boot 2 the
# session S3, boot 3 the session S5 and the cases of DosOpen with an initial
# size (scripts/h10t.py cb); H10T.EXE chooses by what the disk holds. After each boot the
# host checks the image (scripts/h10t.py imagen: the host checker of
# test/comprobador/, built here with the cc of macOS, the SHA-256 of the
# binaries, the transcripts and the files of the sessions). The run is
# kept in out/corridas/h10t/<date and time>-B/: COM2 and COM1 of each boot,
# the transcripts read from the image, the checks (resumen-<N>.txt), the
# SHA-256 of the images and the commit. Exits with 0 if the three boots ended and
# every check passed.

set -euo pipefail
source "$(dirname "$0")/common.sh"

IMAGEN=h10t
CONFIG=${1:-}
[ "$CONFIG" = B ] || die "uso: scripts/h10t_correr.sh B"
in_container && die "h10t_correr.sh corre en macOS"
IMG="$ROOT/out/$CONFIG-$IMAGEN"
[ -f "$IMG/kernel.elf32" ] || die "falta out/$CONFIG-$IMAGEN; ejecute scripts/build.sh $CONFIG $IMAGEN"
DISCOS="$ROOT/out/discos-h10t"
mkdir -p "$DISCOS"
BASE="$IMAGEN-$CONFIG"
DISCO="$DISCOS/$BASE.img"
ANTES="$DISCOS/$BASE-antes.img"
CORRIDA="$ROOT/out/corridas/$IMAGEN/$(date +%Y-%m-%dT%H%M%S)-$CONFIG"
mkdir -p "$CORRIDA"
LOG="$IMG/serial.log"
COM1_LOG="$IMG/com1.log"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
VMX="$IMG/vm/os2sel4.vmx"
COMPROBADOR="$ROOT/out/herramientas/comprobador"

FIN_LOG="$COM1_LOG"
FIN='^S0 H10T\.fin ok='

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
python3 -I "$ROOT/scripts/h10t.py" disco "$DISCO" > "$CORRIDA/disco.txt"
cp "$DISCO" "$ANTES"
sha antes "$DISCO"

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

# Spec H10, H10e: raw disk image on the primary IDE channel, for this run only.
ide0:0.present = "TRUE"
ide0:0.deviceType = "disk"
ide0:0.fileName = "$DISCOS/$BASE.vmdk"
ide0:0.startConnected = "TRUE"
VMX
cp "$VMX" "$CORRIDA/os2sel4.vmx"
echo "$("$VMRUN" | grep -m1 'vmrun version' || true)" > "$CORRIDA/maquina.txt"

# One boot of the image over $DISCO; returns 1 if it did not end in time.
arrancar() {
    local rc=0
    rm -f "$LOG" "$COM1_LOG"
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
    tr -d '\r' < "$LOG" > "$CORRIDA/serial-$1.log"
    tr -d '\r' < "$COM1_LOG" > "$CORRIDA/com1-$1.log"
    return $rc
}

RC=0
for N in 1 2 3; do
    if [ "$N" = 3 ]; then   # the same raw file, with the bytes of the full disk
        ANTES="$DISCOS/$BASE-antes3.img"
        python3 -I "$ROOT/scripts/h10t.py" disco "$ANTES" --lleno > "$CORRIDA/disco-3.txt"
        cat "$ANTES" > "$DISCO"
        sha antes-3 "$DISCO"
    fi
    echo "== $IMAGEN $CONFIG: arranque $N"
    arrancar "$N" || RC=1
    cp "$DISCO" "$DISCOS/$BASE-tras$N.img"
    sha "despues-$N" "$DISCO"
    RESUMEN="$CORRIDA/resumen-$N.txt"
    {
        echo "== $IMAGEN en $CONFIG, arranque $N"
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
        if grep -a '^files: disco falla' "$CORRIDA/serial-$N.log" > /dev/null; then
            echo "FALLA  $(grep -a -m1 '^files: disco falla' "$CORRIDA/serial-$N.log")"
        else
            echo "ok     ninguna falla del dispositivo en COM2"
        fi
        # The lines of the launcher (COM1): the boot it chose and every session.
        grep -a '^S0 H10T\.' "$CORRIDA/com1-$N.log" > "$CORRIDA/lanzador-$N.txt" || true
        case $N in 1) SESIONES="s1 s2 s4" ;; 2) SESIONES="s3" ;; *) SESIONES="s5" ;; esac
        if grep -aqx "S0 H10T.inicio arranque=$N" "$CORRIDA/lanzador-$N.txt"; then
            echo "ok     H10T eligió el arranque $N"
        else
            echo "FALLA  H10T no eligió el arranque $N: $(grep -a -m1 'inicio' "$CORRIDA/lanzador-$N.txt" || echo 'sin línea')"
        fi
        for S in $SESIONES; do
            for CAMPO in disk_rc=0 dir_rc=0 in_rc=0 out_rc=0 dup_rc=0 restore_rc=0 exec_rc=0 \
                code_terminate=0x00000000 code_result=0x00000000; do
                if grep -aqx "S0 H10T.$S $CAMPO" "$CORRIDA/lanzador-$N.txt"; then
                    echo "ok     H10T $S $CAMPO"
                else
                    echo "FALLA  H10T $S: $(grep -a "^S0 H10T.$S ${CAMPO%%=*}=" "$CORRIDA/lanzador-$N.txt" || echo "sin ${CAMPO%%=*}")"
                fi
            done
        done
        grep -aqx 'S0 H10T.fin ok=1' "$CORRIDA/lanzador-$N.txt" && echo "ok     H10T fin" || echo "FALLA  falta «S0 H10T.fin ok=1»"
        if [ "$N" = 3 ]; then
            echo "== DosOpen con tamaño inicial, frente a ArcaOS (scripts/h10t.py cb)"
            python3 -I "$ROOT/scripts/h10t.py" cb "$CORRIDA/lanzador-3.txt" || echo "rc=1"
        fi
        ARGS=(--arranque "$N" --antes "$ANTES" --comprobador "$COMPROBADOR" --salida "$CORRIDA/arranque-$N")
        [ "$N" = 2 ] && ARGS+=(--tras1 "$DISCOS/$BASE-tras1.img")
        echo "== imagen tras el arranque $N (scripts/h10t.py imagen)"
        python3 -I "$ROOT/scripts/h10t.py" imagen "$DISCO" "${ARGS[@]}" || echo "rc=1"
    } > "$RESUMEN"
    grep -aqE '^(FALLA|rc=1)' "$RESUMEN" && RC=1
    cat "$RESUMEN"
done

{
    echo "commit $(git -C "$ROOT" rev-parse HEAD)"
    echo "cambios sin commit:"
    git -C "$ROOT" status --short
} > "$CORRIDA/commit.txt"
(cd "$ROOT" && for f in "out/$CONFIG-$IMAGEN/kernel.elf32" "out/$CONFIG-$IMAGEN/roottask.elf" \
    "out/$CONFIG-$IMAGEN/os2sel4.iso"; do shasum -a 256 "$f"; done) > "$CORRIDA/sha256.txt"
# serial.log and com1.log of the image keep the last boot, as in the other tests.
echo "rc=$RC" > "$CORRIDA/rc.txt"
echo "$IMAGEN $CONFIG: corrida guardada en ${CORRIDA#"$ROOT"/} (rc=$RC)"
exit "$RC"
