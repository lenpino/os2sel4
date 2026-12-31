#!/usr/bin/env bash
# Tests of the image h10 (Spec H10, H10e, sections 3, 5 and 9, and the
# precisions of round e2; D-350; B only; test/h10/imagen/README.md).
#
# Usage: scripts/test-h10.sh B [--manual]
#
# Without --manual, the automatic part (also run by scripts/ci.sh --run, an
# explicit exception of D-350, 5): the VM runs without a window, with the VNC
# server of the VM on 127.0.0.1:5973 only (checked before any key; otherwise
# the VM is powered off and the run fails). scripts/h10.py teclas plays
# test/h10/imagen/secuencia.txt, synchronized by COM2. After the power-off:
# COM2 (H10SH.EXE ended with 0, and no process started after it), the
# SHA-256 of H10SH.EXE in the CPIO, the host checker and the files of the
# session read from the disk. Kept in out/corridas/h10/<date and time>-B/;
# serial.log and com1.log stay in out/B-h10/ for scripts/ci.sh. Exits with 0
# if every check passed.
#
# With --manual, the demonstration by hand of the promoter, with the list of
# test/h10/imagen/README.md. It needs a terminal, and it uses the image of
# the last automatic run that passed (or of H10_CORRIDA, a folder of
# out/corridas/h10/), without rebuilding it: it does not start if the
# SHA-256 of out/B-h10/ differ from those of that run, or if another VM of
# h10 is running (it does not power it off). Everything stays in
# out/corridas/h10/<date and time>-B-manual/: the VM, COM2, a new disk, the
# captures and the summary. After step 16 (EXIT) the promoter presses Enter
# in the terminal; the script looks for the end of H10SH.EXE in COM2 and
# records the demonstration as «completa», or, after a confirmation,
# «incompleta». Ctrl+C in the terminal powers off only that VM, keeps what
# was gathered and records «interrumpida». There is no time limit.
# H10_ETIQUETA replaces «manual» in the name of the folder, and H10_VENTANA=0
# runs without a window: both only for the tests of this ending.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "uso: scripts/test-h10.sh B [--manual] (la imagen h10 solo existe en B)"
MANUAL=0
case "${2:-}" in
    "") ;;
    --manual) MANUAL=1 ;;
    *) die "opción desconocida «${2}» (use --manual u omítala)" ;;
esac
in_container && die "test-h10.sh corre en macOS"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
IMG="$ROOT/out/B-h10"
ISO="$IMG/os2sel4.iso"
[ -f "$ISO" ] || die "falta out/B-h10/os2sel4.iso; ejecute scripts/build.sh B h10"
CPIO="$ROOT/out/build-B-h10/test/h10/imagen/cpio"
COMPROBADOR="$ROOT/out/herramientas/comprobador"
SELLO=$(date +%Y-%m-%dT%H%M%S)

# The host checker, built with the cc of macOS (it includes nothing of lib/).
mkdir -p "$ROOT/out/herramientas"
cc -std=c11 -O2 -Wall -Wextra -Werror -o "$COMPROBADOR" "$ROOT/test/comprobador/principal.c" \
    "$ROOT/test/comprobador/comprobador.c"

# Writes the .vmx of a run: the ISO of out/B-h10, COM1 and COM2 to files, the
# disk on the primary IDE channel and the VNC server on 127.0.0.1:PORT.
escribir_vmx() {
    local vmx=$1 com2=$2 com1=$3 vmdk=$4 port=$5
    sed -e "s|@ISO@|$ISO|" -e "s|@SERIAL_LOG@|$com2|" -e "s|@COM1_LOG@|$com1|" \
        "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$vmx"
    cat >> "$vmx" <<VMX

# Spec H10, H10e: raw disk image on the primary IDE channel, for this run only.
ide0:0.present = "TRUE"
ide0:0.deviceType = "disk"
ide0:0.fileName = "$vmdk"
ide0:0.startConnected = "TRUE"

# VNC server of the VM for this run only, on 127.0.0.1 (D-315).
RemoteDisplay.vnc.enabled = "TRUE"
RemoteDisplay.vnc.port = "$port"
RemoteDisplay.vnc.ip = "127.0.0.1"
VMX
}

# Waits until the VNC server listens, then checks that it listens on
# 127.0.0.1 only. The limit only makes the run fail.
vnc_comprobar() {
    local port=$1 salida=$2 start=$SECONDS
    local tabla
    # Without a pipe into grep -q (BUG-015).
    until tabla=$(netstat -an -p tcp 2>/dev/null) && grep -qE "[.:]$port[[:space:]].*LISTEN" <<< "$tabla"; do
        [ $((SECONDS - start)) -lt 60 ] || { echo "el VNC de la VM no escucha en el puerto $port" > "$salida"; return 1; }
        sleep 1
    done
    vnc_solo_local "$port" > "$salida"
}

# Waits until vmware-vmx has released the VM of $VMX.
esperar_liberada() {
    for _ in $(seq 1 30); do
        "$VMRUN" -T fusion list | grep -qF "$VMX" || return 0
        sleep 1
    done
}

sha_imagen() {
    (cd "$ROOT" && for f in out/B-h10/kernel.elf32 out/B-h10/roottask.elf out/B-h10/os2sel4.iso; do
        shasum -a 256 "$f"; done)
}

commit_txt() {
    {
        echo "commit $(git -C "$ROOT" rev-parse HEAD)"
        echo "cambios sin commit:"
        git -C "$ROOT" status --short
    } > "$1"
}

if [ "$MANUAL" = 0 ]; then
    # --- The automatic part ----------------------------------------------------------------
    PORT=5973
    CORRIDA="$ROOT/out/corridas/h10/$SELLO-B"
    mkdir -p "$CORRIDA"
    DISCOS="$ROOT/out/discos-h10"
    mkdir -p "$DISCOS"
    DISCO="$DISCOS/h10-B.img"
    ANTES="$DISCOS/h10-B-antes.img"
    VMX="$IMG/vm/os2sel4.vmx"
    LOG="$IMG/serial.log"
    COM1_LOG="$IMG/com1.log"
    RC=0
    python3 -I "$ROOT/scripts/h10.py" cpio "$CPIO" | tee "$CORRIDA/cpio.txt" || RC=1
    rm -f "$DISCOS"/h10-B*.img "$DISCOS"/h10-B*.vmdk
    python3 -I "$ROOT/scripts/h10.py" disco "$DISCO" > "$CORRIDA/disco.txt"
    cp "$DISCO" "$ANTES"
    echo "antes $(shasum -a 256 "$DISCO" | cut -d' ' -f1)" > "$CORRIDA/sha256-disco.txt"
    if "$VMRUN" -T fusion list | grep -qF "$VMX"; then
        "$VMRUN" -T fusion stop "$VMX" hard
    fi
    rm -rf "$IMG/vm"
    mkdir -p "$IMG/vm"
    python3 -I "$ROOT/scripts/h9_imagen.py" vmdk "$DISCO" "$DISCOS/h10-B.vmdk" > /dev/null
    rm -f "$LOG" "$COM1_LOG"
    escribir_vmx "$VMX" "$LOG" "$COM1_LOG" "$DISCOS/h10-B.vmdk" "$PORT"
    cp "$VMX" "$CORRIDA/os2sel4.vmx"
    echo "$("$VMRUN" | grep -m1 'vmrun version' || true)" > "$CORRIDA/maquina.txt"
    trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true' EXIT
    "$VMRUN" -T fusion start "$VMX" nogui
    touch "$LOG" "$COM1_LOG"
    start=$SECONDS
    until log_contiene '^os2: exec H10SH\.EXE ' "$LOG"; do
        [ $((SECONDS - start)) -lt 300 ] || die "H10SH.EXE no arrancó en 300 s (ver $LOG)"
        sleep 1
    done
    if ! vnc_comprobar "$PORT" "$CORRIDA/vnc-escucha.txt"; then
        cat "$CORRIDA/vnc-escucha.txt"
        die "el VNC de la VM no escucha solo en 127.0.0.1:$PORT; apago la VM sin enviar teclas"
    fi
    cat "$CORRIDA/vnc-escucha.txt"
    echo "== teclas por VNC (scripts/h10.py teclas)"
    TECLAS=ok
    python3 -I "$ROOT/scripts/h10.py" teclas "$PORT" "$LOG" "$CORRIDA" || { RC=1; TECLAS=FALLA; }
    "$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true
    trap - EXIT
    esperar_liberada
    tr -d '\r' < "$LOG" > "$CORRIDA/serial.log"
    tr -d '\r' < "$COM1_LOG" > "$CORRIDA/com1.log"
    cp "$DISCO" "$DISCOS/h10-B-despues.img"
    echo "despues $(shasum -a 256 "$DISCO" | cut -d' ' -f1)" >> "$CORRIDA/sha256-disco.txt"
    {
        echo "== h10 en B"
        cat "$CORRIDA/cpio.txt"
        echo "== teclas (scripts/h10.py teclas: $TECLAS)"
        sed 's/^/       /' "$CORRIDA/teclas.txt"
        python3 -I "$ROOT/scripts/h10.py" com2 "$CORRIDA/serial.log" || echo "rc=1"
        if grep -aq 'estado no declarado' "$CORRIDA/serial.log"; then
            echo "FALLA  $(grep -a -m1 'estado no declarado' "$CORRIDA/serial.log")"
        else
            echo "ok     ningún estado no declarado en COM2"
        fi
        echo "== imagen tras la corrida (scripts/h10.py imagen)"
        python3 -I "$ROOT/scripts/h10.py" imagen "$DISCO" --antes "$ANTES" --comprobador "$COMPROBADOR" \
            --salida "$CORRIDA/archivos" || echo "rc=1"
    } > "$CORRIDA/resumen.txt"
    grep -aqE '^(FALLA|rc=1)' "$CORRIDA/resumen.txt" && RC=1
    cat "$CORRIDA/resumen.txt"
    commit_txt "$CORRIDA/commit.txt"
    { sha_imagen; (cd "$ROOT" && shasum -a 256 out/guest/H10SH.EXE); } > "$CORRIDA/sha256.txt"
    echo "rc=$RC" > "$CORRIDA/rc.txt"
    echo "h10 B: corrida guardada en ${CORRIDA#"$ROOT"/} (rc=$RC)"
    exit "$RC"
fi

# --- The demonstration by hand ---------------------------------------------------------------
[ -t 0 ] && [ -t 1 ] || die "la demostración manual necesita una terminal; no empiezo"
if [ -n "${H10_CORRIDA:-}" ]; then
    CIERRE=$H10_CORRIDA
else
    CIERRE=""
    for d in "$ROOT"/out/corridas/h10/*-B; do
        [ -f "$d/rc.txt" ] && grep -qx 'rc=0' "$d/rc.txt" && CIERRE=$d
    done
fi
[ -n "$CIERRE" ] && [ -f "$CIERRE/sha256.txt" ] || die "no hay una corrida automática de h10 que haya pasado"
if ! (cd "$ROOT" && grep ' out/B-h10/' "$CIERRE/sha256.txt" | shasum -a 256 -c --quiet); then
    die "la imagen de out/B-h10 no tiene los SHA-256 de ${CIERRE#"$ROOT"/}; no empiezo"
fi
OTRA=$("$VMRUN" -T fusion list | grep -E '/out/(B-h10|corridas/h10)/' || true)
if [ -n "$OTRA" ]; then
    echo "test-h10: hay otra VM de h10 encendida; no la apago y no empiezo:"
    echo "$OTRA"
    exit 1
fi
PORT=5974
CORRIDA="$ROOT/out/corridas/h10/$SELLO-B-${H10_ETIQUETA:-manual}"
mkdir -p "$CORRIDA/vm"
DISCO="$CORRIDA/disco.img"
VMX="$CORRIDA/vm/os2sel4.vmx"
LOG="$CORRIDA/serial.log"
COM1_LOG="$CORRIDA/com1.log"
python3 -I "$ROOT/scripts/h10.py" disco "$DISCO" > "$CORRIDA/disco.txt"
echo "antes $(shasum -a 256 "$DISCO" | cut -d' ' -f1)" > "$CORRIDA/sha256-disco.txt"
python3 -I "$ROOT/scripts/h9_imagen.py" vmdk "$DISCO" "$CORRIDA/disco.vmdk" > /dev/null
escribir_vmx "$VMX" "$LOG" "$COM1_LOG" "$CORRIDA/disco.vmdk" "$PORT"
{ echo "imagen de la corrida ${CIERRE#"$ROOT"/}"; sha_imagen; } > "$CORRIDA/sha256.txt"
commit_txt "$CORRIDA/commit.txt"

ESTADO=""
FINAL_HECHO=0
vnc() { python3 -I "$ROOT/scripts/h8_vnc.py" 127.0.0.1 "$PORT" "$@"; }
finalizar() {
    [ "$FINAL_HECHO" = 0 ] || return 0
    FINAL_HECHO=1
    trap '' INT
    vnc captura "$CORRIDA/pantalla-final.png" > /dev/null 2>&1 || echo "test-h10: sin la captura final"
    "$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true
    esperar_liberada
    tr -d '\r' < "$LOG" > "$CORRIDA/serial-sin-cr.log" 2>/dev/null || true
    echo "despues $(shasum -a 256 "$DISCO" | cut -d' ' -f1)" >> "$CORRIDA/sha256-disco.txt"
    {
        echo "== h10 en B, demostración manual"
        echo "estado: $ESTADO"
        echo "carpeta: ${CORRIDA#"$ROOT"/}"
        echo "imagen: ${CIERRE#"$ROOT"/}"
        python3 -I "$ROOT/scripts/h10.py" com2 "$CORRIDA/serial-sin-cr.log" || true
        echo "== E:\\CTRLC tras Ctrl+C a mano (scripts/h10.py ctrlc)"
        python3 -I "$ROOT/scripts/h10.py" ctrlc "$DISCO" || true
        echo "== comprobador del anfitrión sobre el disco"
        "$COMPROBADOR" "$DISCO" && echo "comprobador: rc=0" || echo "comprobador: rc=$?"
    } > "$CORRIDA/resumen.txt" 2>&1
    cat "$CORRIDA/resumen.txt"
    echo "test-h10: demostración guardada en ${CORRIDA#"$ROOT"/} ($ESTADO)"
}
interrumpir() {
    ESTADO=interrumpida
    echo
    echo "test-h10: interrumpida con Ctrl+C; apago solo la VM de esta demostración"
    finalizar
    exit 130
}
trap interrumpir INT

if [ "${H10_VENTANA:-1}" = 0 ]; then
    "$VMRUN" -T fusion start "$VMX" nogui
else
    "$VMRUN" -T fusion start "$VMX" gui
fi
touch "$LOG" "$COM1_LOG"
echo "test-h10: esperando el inicio de H10SH.EXE (Ctrl+C aquí interrumpe)"
until log_contiene '^os2: exec H10SH\.EXE ' "$LOG"; do sleep 1; done
if ! vnc_comprobar "$PORT" "$CORRIDA/vnc-escucha.txt"; then
    cat "$CORRIDA/vnc-escucha.txt"
    ESTADO=interrumpida
    echo "test-h10: el VNC de la VM no escucha solo en 127.0.0.1:$PORT; apago la VM"
    finalizar
    exit 1
fi
vnc captura "$CORRIDA/pantalla-inicio.png" > /dev/null 2>&1 || echo "test-h10: sin la captura inicial"
SHPID=$(grep -a -m1 '^os2: exec H10SH\.EXE ' "$LOG" | sed -E 's/.* pid=([0-9]+).*/\1/')
echo "test-h10: H10SH.EXE arrancó. Siga la lista de test/h10/imagen/README.md en la ventana de la VM."
echo "          Después del paso 16 (EXIT), mire la pantalla, vuelva aquí y pulse Intro."
while :; do
    read -r _ || true
    # Only a normal end counts: EXIT, code 0 (BUG-027). The line may end in CR.
    if log_contiene "^os2: fin pid=$SHPID motivo=exit codigo=0([^0-9]|\$)" "$LOG"; then
        ESTADO=completa
        break
    fi
    echo "test-h10: COM2 no tiene el fin normal de H10SH.EXE (EXIT, código 0)."
    printf "          ¿Termino igual y la anoto como incompleta? [s/N] "
    read -r resp || true
    if [ "$resp" = s ] || [ "$resp" = S ]; then
        ESTADO=incompleta
        break
    fi
    echo "test-h10: sigo esperando; pulse Intro después del paso 16."
done
finalizar
[ "$ESTADO" = completa ]
