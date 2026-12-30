#!/usr/bin/env bash
# Baseline of concurrency and performance (Spec SB, section 3): the images lbm
# (A and B) and lbo (B), with one probe (test/lbm/README.md, test/lbo/README.md).
# It measures performance and depends on the machine, so it is not part of
# scripts/ci.sh, like test-h9cm.sh.
#
# Usage: scripts/test-lb.sh [--tcg] A|B lbm|lbo PROBE [RUNS]
#   PROBE  s sleep, t pipe, r read of ram, d open and close on disk,
#          q empty call, n none (the counter alone).
#   RUNS   boots of the image, 1 by default (SB4 uses 5), each one on a fresh
#          disk.
#   --tcg  A only, inside the container: QEMU without acceleration and a short
#          load. It checks the function; its times mean nothing.
#
# Requires the image of scripts/build.sh A|B lbm|lbo. After each boot the host
# checker of test/comprobador/ must find nothing in the image written, and the
# images of every boot must be equal. The runs go to
# out/corridas/lb/<date and time>-<config>-<image>-<probe>/: COM1 and COM2 of
# each boot, the versions of the machine, the commit, the SHA-256, resumen.txt
# and resumen.json (scripts/lb.py). Exits with 0 if every boot ended and every
# check passed; the limits have a verdict in the summary, not in the exit code.

set -euo pipefail
source "$(dirname "$0")/common.sh"

USO="uso: scripts/test-lb.sh [--tcg] A|B lbm|lbo s|t|r|d|q|n [corridas]"
TCG=0
[ "${1:-}" != --tcg ] || { TCG=1; shift; }
CONFIG=${1:-}
IMAGE=${2:-}
PROBE=${3:-}
RUNS=${4:-1}
case "$CONFIG-$IMAGE" in A-lbm|B-lbm|B-lbo) ;; *) die "$USO" ;; esac
[[ "$PROBE" =~ ^[strdqn]$ ]] || die "$USO"
[[ "$RUNS" =~ ^[1-9][0-9]*$ ]] || die "corridas inválidas: $RUNS"
if [ "$TCG" = 1 ]; then
    [ "$CONFIG" = A ] || die "--tcg solo existe en A"
    in_container || die "test-lb.sh --tcg corre dentro del contenedor"
    LOAD=(5 4 8)
else
    in_container && die "test-lb.sh corre en macOS (o en el contenedor con --tcg)"
    # Idle seconds, writes of 65 536 bytes and reads of 16 384 (4 MB, twice). The idle
    # time is longer than the 13 s after which the stop of I-8 usually comes.
    LOAD=(20 64 512)
fi

IMG="$ROOT/out/$CONFIG-$IMAGE"
[ -f "$IMG/kernel.elf32" ] || die "falta out/$CONFIG-$IMAGE; ejecute scripts/build.sh $CONFIG $IMAGE"
TEMPLATE="$ROOT/test/fixtures/h9/plantilla"
DISKS="$ROOT/out/discos-lb"
DISK="$DISKS/$CONFIG-$IMAGE-$PROBE.img"
RUN_DIR="$ROOT/out/corridas/lb/$(date +%Y-%m-%dT%H%M%S)-$CONFIG-$IMAGE-$PROBE"
LOG="$IMG/serial.log"
COM1_LOG="$IMG/com1.log"
[ "$IMAGE" = lbo ] && END_LOG=$COM1_LOG || END_LOG=$LOG
VMRUN=${VMRUN:-"/Applications/VMware Fusion.app/Contents/Library/vmrun"}
VMX="$IMG/vm/os2sel4.vmx"
CHECKER="$ROOT/out/herramientas/comprobador$([ "$TCG" = 0 ] || echo -tcg)"
mkdir -p "$DISKS" "$RUN_DIR" "$ROOT/out/herramientas"

cc -std=c11 -O2 -Wall -Wextra -Werror -o "$CHECKER" "$ROOT/test/comprobador/principal.c" \
    "$ROOT/test/comprobador/comprobador.c"

sha() { if command -v sha256sum >/dev/null; then sha256sum "$@"; else shasum -a 256 "$@"; fi; }

{
    uname -srm
    if command -v sw_vers >/dev/null; then sw_vers; fi
    if [ "$CONFIG" = B ]; then
        [ -x "$VMRUN" ] || die "no existe vmrun en «${VMRUN}»"
        "$VMRUN" | grep -m1 'vmrun version' || true
    elif [ "$TCG" = 1 ]; then
        qemu-system-x86_64 --version | head -1
    else
        "${QEMU_X86:-$(brew --prefix qemu)/bin/qemu-system-x86_64}" --version | head -1
    fi
} > "$RUN_DIR/maquina.txt"

wait_end() {
    local limit=$1 start=$SECONDS
    while [ $((SECONDS - start)) -lt "$limit" ]; do
        log_contiene '^LB OK|LB FALLA' "$END_LOG" && return 0
        log_contiene 'LB FALLA' "$LOG" && return 0
        sleep 1
    done
    echo "test-lb: el arranque no terminó en $limit s"
    return 1
}

boot() {
    local rc=0 qpid
    rm -f "$LOG" "$COM1_LOG"
    if [ "$TCG" = 1 ]; then
        "$ROOT/scripts/run-qemu.sh" --tcg --imagen "$IMAGE" --disco "$DISK" > "$RUN_DIR/run-qemu-$1.txt" 2>&1 &
        qpid=$!
        wait_end 400 || rc=1
        kill "$qpid" 2>/dev/null || true
        wait "$qpid" 2>/dev/null || true
    elif [ "$CONFIG" = A ]; then
        local qmp="$IMG/qmp.sock"
        "$ROOT/scripts/run-qemu.sh" --imagen "$IMAGE" --qmp "$qmp" --disco "$DISK" > "$RUN_DIR/run-qemu-$1.txt" 2>&1 &
        qpid=$!
        sleep 1
        wait_end 550 || rc=1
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
        python3 -I "$ROOT/scripts/h9_imagen.py" vmdk "$DISK" "${DISK%.img}.vmdk" > /dev/null
        sed -e "s|@ISO@|$IMG/os2sel4.iso|" -e "s|@SERIAL_LOG@|$LOG|" -e "s|@COM1_LOG@|$COM1_LOG|" \
            "$ROOT/scripts/fusion/os2sel4.vmx.in" > "$VMX"
        cat >> "$VMX" <<VMX

# Spec SB, section 3: raw disk image on the primary IDE channel, for this run only.
ide0:0.present = "TRUE"
ide0:0.deviceType = "disk"
ide0:0.fileName = "${DISK%.img}.vmdk"
ide0:0.startConnected = "TRUE"
VMX
        trap '"$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true' EXIT
        "$VMRUN" -T fusion start "$VMX" nogui
        touch "$LOG" "$COM1_LOG"
        wait_end 900 || rc=1
        sleep 1
        "$VMRUN" -T fusion stop "$VMX" hard >/dev/null 2>&1 || true
        trap - EXIT
        # The image is read only after vmware-vmx has released the disk.
        for _ in $(seq 1 30); do
            "$VMRUN" -T fusion list | grep -qF "$VMX" || break
            sleep 1
        done
    fi
    cp "$LOG" "$RUN_DIR/serial-$1.log"
    cp "$COM1_LOG" "$RUN_DIR/com1-$1.log"
    return $rc
}

RC=0
for k in $(seq 1 "$RUNS"); do
    python3 -I "$ROOT/scripts/lb.py" disco "$PROBE" "${LOAD[@]}" "$TEMPLATE" "$DISK" > "$RUN_DIR/disco.txt"
    r=0
    boot "$k" || r=1
    if ! "$CHECKER" "$DISK" > "$RUN_DIR/comprobador-$k.txt" 2>&1; then
        echo "test-lb: arranque $k: el comprobador del anfitrión tiene hallazgos"
        r=1
    fi
    echo "$k $(sha "$DISK" | cut -d' ' -f1)" >> "$RUN_DIR/sha256-imagenes.txt"
    echo "test-lb: arranque $k de $RUNS: rc=$r"
    [ "$r" -eq 0 ] || RC=1
done
if [ "$(cut -d' ' -f2 "$RUN_DIR/sha256-imagenes.txt" | sort -u | wc -l)" -ne 1 ]; then
    echo "test-lb: las imágenes de los arranques difieren"
    RC=1
fi
{
    echo "commit $(git -C "$ROOT" rev-parse HEAD 2>/dev/null || echo desconocido)"
    echo "cambios sin commit:"
    git -C "$ROOT" status --short 2>/dev/null || true
} > "$RUN_DIR/commit.txt"
(cd "$ROOT" && sha "out/$CONFIG-$IMAGE/kernel.elf32" "out/$CONFIG-$IMAGE/roottask.elf") > "$RUN_DIR/sha256.txt"
python3 -I "$ROOT/scripts/lb.py" resumen --json "$RUN_DIR/resumen.json" "$CONFIG" "$IMAGE" "$RUN_DIR" \
    | tee "$RUN_DIR/resumen.txt" || RC=1
echo "rc=$RC" >> "$RUN_DIR/resumen.txt"
echo "test-lb: corrida guardada en ${RUN_DIR#"$ROOT"/} (rc=$RC)"
exit "$RC"
