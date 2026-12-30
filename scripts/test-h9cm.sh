#!/usr/bin/env bash
# Measurements of Spec SC, section 6 (A and B): the image h9cm, whose native
# client makes the requests of section 2.2 of the spec on the FAT16 volume of
# the disk (test/h9cm/README.md). It measures performance and depends on the
# machine, so it is not part of scripts/ci.sh, like test-h10am.sh.
#
# Usage: scripts/test-h9cm.sh A|B [RUNS [DISK [IMAGE]]]
#   RUNS  boots of the image, 1 by default, each one on a fresh disk.
#   DISK  plantilla (default): the H9 template, first free cluster 17;
#         lejos: the same with the first free cluster at 60 000.
#   IMAGE  h9cm (default), or h9cms: the same image with the time stamps of
#         files (Spec SB, criterion 2; scripts/test-lb-perturba.sh).
#
# Requires the image of scripts/build.sh A|B IMAGE. After each boot the host
# checker of test/comprobador/ must find nothing in the image written, and the
# images of every boot must be equal. The runs go to
# out/corridas/h9cm/<date and time>-<config>-<disk>/: COM1 and COM2 of each
# boot, the SHA-256 of the images, resumen.txt and resumen.json
# (scripts/h9cm.py). Exits with 0 if every boot ended and every check passed;
# the times have no threshold.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = A ] || [ "$CONFIG" = B ] || die "uso: scripts/test-h9cm.sh A|B [corridas [plantilla|lejos]]"
RUNS=${2:-1}
[[ "$RUNS" =~ ^[1-9][0-9]*$ ]] || die "corridas inválidas: $RUNS"
DISK_KIND=${3:-plantilla}
case "$DISK_KIND" in plantilla|lejos) ;; *) die "disco inválido: $DISK_KIND (use plantilla o lejos)" ;; esac
IMAGE=${4:-h9cm}
case "$IMAGE" in h9cm|h9cms) ;; *) die "imagen inválida: $IMAGE (use h9cm o h9cms)" ;; esac
in_container && die "test-h9cm.sh corre en macOS"

IMG="$ROOT/out/$CONFIG-$IMAGE"
[ -f "$IMG/kernel.elf32" ] || die "falta out/$CONFIG-$IMAGE; ejecute scripts/build.sh $CONFIG $IMAGE"
TEMPLATE="$ROOT/test/fixtures/h9/plantilla"
DISKS="$ROOT/out/discos-h9cm"
DISK="$DISKS/h9cm-$CONFIG-$DISK_KIND.img"
RUN_DIR="$ROOT/out/corridas/h9cm/$(date +%Y-%m-%dT%H%M%S)-$CONFIG-$DISK_KIND$([ "$IMAGE" = h9cm ] || echo "-$IMAGE")"
LOG="$IMG/serial.log"
COM1_LOG="$IMG/com1.log"
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
VMX="$IMG/vm/os2sel4.vmx"
CHECKER="$ROOT/out/herramientas/comprobador"
mkdir -p "$DISKS" "$RUN_DIR" "$ROOT/out/herramientas"

cc -std=c11 -O2 -Wall -Wextra -Werror -o "$CHECKER" "$ROOT/test/comprobador/principal.c" \
    "$ROOT/test/comprobador/comprobador.c"

if [ "$CONFIG" = B ]; then
    [ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
    "$VMRUN" | grep -m1 'vmrun version' > "$RUN_DIR/maquina.txt" || true
else
    "${QEMU_X86:-$(brew --prefix qemu)/bin/qemu-system-x86_64}" --version | head -1 > "$RUN_DIR/maquina.txt"
fi

wait_end() {
    local limit=$1 start=$SECONDS
    while [ $((SECONDS - start)) -lt "$limit" ]; do
        log_contiene '^H9CM (OK|FALLA)' "$LOG" && return 0
        sleep 1
    done
    echo "test-h9cm: el arranque no terminó en $limit s"
    return 1
}

boot() {
    local rc=0
    rm -f "$LOG" "$COM1_LOG"
    if [ "$CONFIG" = A ]; then
        local qmp="$IMG/qmp.sock" qpid
        "$ROOT/scripts/run-qemu.sh" --imagen "$IMAGE" --qmp "$qmp" --disco "$DISK" > "$RUN_DIR/run-qemu-$1.txt" 2>&1 &
        qpid=$!
        sleep 1
        wait_end 300 || rc=1
        python3 - "$qmp" <<'PY'
import json, socket, sys, time
s = socket.socket(socket.AF_UNIX)
s.connect(sys.argv[1])
s.recv(4096)
for order in ("qmp_capabilities", "quit"):
    s.sendall(json.dumps({"execute": order}).encode() + b"\n")
    time.sleep(0.3)
PY
        wait "$qpid" || rc=1
    else
        rm -rf "$IMG/vm"
        mkdir -p "$IMG/vm"
        python3 -I "$ROOT/scripts/h9_imagen.py" vmdk "$DISK" "$DISKS/h9cm-B-$DISK_KIND.vmdk" > /dev/null
        sed -e "s|@ISO@|$IMG/os2sel4.iso|" -e "s|@SERIAL_LOG@|$LOG|" -e "s|@COM1_LOG@|$COM1_LOG|" \
            "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$VMX"
        cat >> "$VMX" <<VMX

# Spec SC, section 6: raw disk image on the primary IDE channel, for this run only.
ide0:0.present = "TRUE"
ide0:0.deviceType = "disk"
ide0:0.fileName = "$DISKS/h9cm-B-$DISK_KIND.vmdk"
ide0:0.startConnected = "TRUE"
VMX
        trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true' EXIT
        "$VMRUN" -T fusion start "$VMX" nogui
        touch "$LOG" "$COM1_LOG"
        wait_end 600 || rc=1
        sleep 1
        "$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true
        trap - EXIT
        # The image is read only after vmware-vmx has released the disk.
        for _ in $(seq 1 30); do
            "$VMRUN" -T fusion list | grep -qF "$VMX" || break
            sleep 1
        done
    fi
    tr -d '\r' < "$LOG" > "$RUN_DIR/serial-$1.log"
    tr -d '\r' < "$COM1_LOG" > "$RUN_DIR/com1-$1.log"
    return $rc
}

RC=0
LOGS=()
for k in $(seq 1 "$RUNS"); do
    if [ "$DISK_KIND" = plantilla ]; then
        python3 -I "$ROOT/scripts/h9a_plantilla.py" reconstruir "$TEMPLATE" "$DISK" > "$RUN_DIR/disco.txt"
    else
        python3 -I "$ROOT/scripts/h9cm.py" disco lejos "$TEMPLATE" "$DISK" > "$RUN_DIR/disco.txt"
    fi
    r=0
    boot "$k" || r=1
    LOGS+=("$RUN_DIR/serial-$k.log")
    if ! "$CHECKER" "$DISK" > "$RUN_DIR/comprobador-$k.txt" 2>&1; then
        echo "test-h9cm: arranque $k: el comprobador del anfitrión tiene hallazgos"
        r=1
    fi
    echo "$k $(shasum -a 256 "$DISK" | cut -d' ' -f1)" >> "$RUN_DIR/sha256-imagenes.txt"
    if grep -aq 'files: disco falla\|estado no declarado' "$RUN_DIR/serial-$k.log"; then
        echo "test-h9cm: arranque $k: falla del disco o estado no declarado en COM2"
        r=1
    fi
    echo "test-h9cm: arranque $k de $RUNS: rc=$r"
    [ "$r" -eq 0 ] || RC=1
done
if [ "$(cut -d' ' -f2 "$RUN_DIR/sha256-imagenes.txt" | sort -u | wc -l)" -ne 1 ]; then
    echo "test-h9cm: las imágenes de los arranques difieren"
    RC=1
fi
{
    echo "commit $(git -C "$ROOT" rev-parse HEAD)"
    echo "cambios sin commit:"
    git -C "$ROOT" status --short
} > "$RUN_DIR/commit.txt"
(cd "$ROOT" && shasum -a 256 "out/$CONFIG-$IMAGE/kernel.elf32" "out/$CONFIG-$IMAGE/roottask.elf") > "$RUN_DIR/sha256.txt"
python3 -I "$ROOT/scripts/h9cm.py" resumen --json "$RUN_DIR/resumen.json" "${LOGS[@]}" | tee "$RUN_DIR/resumen.txt" || RC=1
echo "rc=$RC" >> "$RUN_DIR/resumen.txt"
echo "test-h9cm: corrida guardada en ${RUN_DIR#"$ROOT"/} (rc=$RC)"
exit "$RC"
