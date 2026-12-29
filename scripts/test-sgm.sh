#!/usr/bin/env bash
# Measurement of Spec SG, R5 (B only): the image sgm, whose guest deletes a
# large file while another process calls without stop (test/sgm/README.md). It
# measures performance and depends on the machine, so it is not part of
# scripts/ci.sh, like test-h9cm.sh.
#
# Usage: scripts/test-sgm.sh B [RUNS]
#   RUNS  boots of the image, 1 by default, each one on a fresh disk.
#
# Requires the image of scripts/build.sh B sgm. After each boot the host
# checker of test/comprobador/ must find nothing in the image written, and the
# images of every boot must be equal. The runs go to
# out/corridas/sgm/<date and time>-B/: COM1 and COM2 of each boot, the SHA-256
# of the images and resumen.txt (scripts/sgm.py). Exits with 0 if every boot
# ended and every check passed; the times have no threshold.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "uso: scripts/test-sgm.sh B [corridas]"
RUNS=${2:-1}
[[ "$RUNS" =~ ^[1-9][0-9]*$ ]] || die "corridas inválidas: $RUNS"
in_container && die "test-sgm.sh corre en macOS"

IMG="$ROOT/out/$CONFIG-sgm"
[ -f "$IMG/kernel.elf32" ] || die "falta out/$CONFIG-sgm; ejecute scripts/build.sh $CONFIG sgm"
TEMPLATE="$ROOT/test/fixtures/h9/plantilla"
DISKS="$ROOT/out/discos-sgm"
DISK="$DISKS/sgm-$CONFIG.img"
RUN_DIR="$ROOT/out/corridas/sgm/$(date +%Y-%m-%dT%H%M%S)-$CONFIG"
LOG="$IMG/serial.log"
COM1_LOG="$IMG/com1.log"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
VMX="$IMG/vm/os2sel4.vmx"
CHECKER="$ROOT/out/herramientas/comprobador"
mkdir -p "$DISKS" "$RUN_DIR" "$ROOT/out/herramientas"

cc -std=c11 -O2 -Wall -Wextra -Werror -o "$CHECKER" "$ROOT/test/comprobador/principal.c" \
    "$ROOT/test/comprobador/comprobador.c"

[ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
"$VMRUN" | grep -m1 'vmrun version' > "$RUN_DIR/maquina.txt" || true

wait_end() {
    local limit=$1 start=$SECONDS
    while [ $((SECONDS - start)) -lt "$limit" ]; do
        log_contiene '^S0 SGM\.fin ok=' "$COM1_LOG" && return 0
        sleep 1
    done
    echo "test-sgm: el arranque no terminó en $limit s"
    return 1
}

boot() {
    local rc=0
    rm -f "$LOG" "$COM1_LOG"
    rm -rf "$IMG/vm"
    mkdir -p "$IMG/vm"
    python3 -I "$ROOT/scripts/h9_imagen.py" vmdk "$DISK" "$DISKS/sgm-B.vmdk" > /dev/null
    sed -e "s|@ISO@|$IMG/os2sel4.iso|" -e "s|@SERIAL_LOG@|$LOG|" -e "s|@COM1_LOG@|$COM1_LOG|" \
        "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$VMX"
    cat >> "$VMX" <<VMX

# Spec SG, R5: raw disk image on the primary IDE channel, for this run only.
ide0:0.present = "TRUE"
ide0:0.deviceType = "disk"
ide0:0.fileName = "$DISKS/sgm-B.vmdk"
ide0:0.startConnected = "TRUE"
VMX
    trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true' EXIT
    "$VMRUN" -T fusion start "$VMX" nogui
    touch "$LOG" "$COM1_LOG"
    wait_end 300 || rc=1
    sleep 1
    "$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true
    trap - EXIT
    # The image is read only after vmware-vmx has released the disk.
    for _ in $(seq 1 30); do
        "$VMRUN" -T fusion list | grep -qF "$VMX" || break
        sleep 1
    done
    tr -d '\r' < "$LOG" > "$RUN_DIR/serial-$1.log"
    tr -d '\r' < "$COM1_LOG" > "$RUN_DIR/com1-$1.log"
    return $rc
}

RC=0
for k in $(seq 1 "$RUNS"); do
    python3 -I "$ROOT/scripts/sgm.py" disco "$TEMPLATE" "$DISK" > "$RUN_DIR/disco.txt"
    r=0
    boot "$k" || r=1
    if ! "$CHECKER" "$DISK" > "$RUN_DIR/comprobador-$k.txt" 2>&1; then
        echo "test-sgm: arranque $k: el comprobador del anfitrión tiene hallazgos"
        r=1
    fi
    echo "$k $(shasum -a 256 "$DISK" | cut -d' ' -f1)" >> "$RUN_DIR/sha256-imagenes.txt"
    if grep -aq 'files: disco falla\|estado no declarado' "$RUN_DIR/serial-$k.log"; then
        echo "test-sgm: arranque $k: falla del disco o estado no declarado en COM2"
        r=1
    fi
    echo "test-sgm: arranque $k de $RUNS: rc=$r"
    [ "$r" -eq 0 ] || RC=1
done
if [ "$(cut -d' ' -f2 "$RUN_DIR/sha256-imagenes.txt" | sort -u | wc -l)" -ne 1 ]; then
    echo "test-sgm: las imágenes de los arranques difieren"
    RC=1
fi
{
    echo "commit $(git -C "$ROOT" rev-parse HEAD)"
    echo "cambios sin commit:"
    git -C "$ROOT" status --short
} > "$RUN_DIR/commit.txt"
(cd "$ROOT" && shasum -a 256 "out/$CONFIG-sgm/kernel.elf32" "out/$CONFIG-sgm/roottask.elf") > "$RUN_DIR/sha256.txt"
python3 -I "$ROOT/scripts/sgm.py" resumen "$RUN_DIR" "$RUNS" | tee "$RUN_DIR/resumen.txt" || RC=1
echo "rc=$RC" >> "$RUN_DIR/resumen.txt"
echo "test-sgm: corrida guardada en ${RUN_DIR#"$ROOT"/} (rc=$RC)"
exit "$RC"
