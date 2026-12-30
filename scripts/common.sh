# Common functions of the S1 scripts. Included with «source».

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
IMAGE=os2sel4-build

# Every script creates, changes or deletes files under ROOT, and container_run
# mounts it (decision of 30 November 2026, Spec H7, R5). ROOT must be, without
# ambiguity, the root of this repository: this file is its scripts/common.sh,
# scripts/ci.sh exists, and it is the top level of git. Sourced from a shell
# without BASH_SOURCE (zsh), ROOT would be the parent of the current directory:
# then nothing runs.
comprobar_root() {
    local top
    if [ -z "${BASH_SOURCE[0]:-}" ] || [ ! "$ROOT/scripts/common.sh" -ef "${BASH_SOURCE[0]}" ] ||
        [ ! -f "$ROOT/scripts/ci.sh" ]; then
        echo "error: ROOT=«$ROOT» no es la raíz del repositorio os2sel4" >&2
        return 1
    fi
    if ! top=$(git -C "$ROOT" rev-parse --show-toplevel 2>/dev/null) || [ ! "$top" -ef "$ROOT" ]; then
        echo "error: ROOT=«$ROOT» no es el nivel superior de git («${top:-sin git}»)" >&2
        return 1
    fi
}
comprobar_root || { return 1 2>/dev/null || exit 1; }

# True if the script runs inside the build container.
in_container() { [ "${OS2SEL4_CONTAINER:-}" = 1 ]; }

# If the script was called from macOS, re-runs it in the container with the
# repository mounted at /os2sel4. CI_DESDE_HOST tells scripts/preflight.py
# that the conditions of the host were already checked there.
# Usage: container_exec "$0" "$@"
container_exec() {
    in_container && return 0
    local script=$1; shift
    docker build -q -t "$IMAGE" "$ROOT/build" >/dev/null
    local tty=()
    [ -t 0 ] && [ -t 1 ] && tty=(-it)
    exec docker run --rm ${tty[@]+"${tty[@]}"} -e CI_DESDE_HOST=1 \
        -v "$ROOT:/os2sel4" -w /os2sel4 \
        "$IMAGE" "scripts/$(basename "$script")" "$@"
}

# Keeps the first failed attempt of a checker before it is run again (Spec SM,
# R6): the logs are copied to <file>.intento1 and the message of that attempt is
# printed. A later run of the checker may give another result on the same log.
# Usage: conservar_intento <message> <file>...
conservar_intento() {
    local mensaje=$1 f; shift
    for f in "$@"; do
        [ -f "$f" ] && cp "$f" "$f.intento1"
    done
    echo "primer intento fallido: $mensaje (registros guardados como *.intento1)"
}

die() { echo "error: $*" >&2; exit 1; }

# Validates the configuration name (A or B).
check_config() {
    case "${1:-}" in
        A|B) ;;
        *) die "configuración desconocida «${1:-}» (use A o B)" ;;
    esac
}

# Kernel command line of every image (Spec S7, R3; D-61): the kernel and
# seL4_DebugPutChar write to COM2 (serial.log); COM1 (com1.log) is left for
# the console server. QEMU receives it with -append and B in the multiboot
# line of grub.cfg.
KERNEL_CMDLINE="console_port=0x2f8 debug_port=0x2f8"

# Runs a command in the container (or directly if already inside it), without
# replacing the current script. Paths must be relative to the root.
container_run() {
    if in_container; then
        (cd "$ROOT" && "$@")
        return
    fi
    docker build -q -t "$IMAGE" "$ROOT/build" >/dev/null
    docker run --rm -e CI_DESDE_HOST=1 -v "$ROOT:/os2sel4" -w /os2sel4 "$IMAGE" "$@"
}

# Boot lines of the time server in COM2 (Spec ST, R2): calibration, warning
# if and only if the counter is not invariant, IRQ on the expected pin and
# «S3 servidor time listo». Compensates the ST masks of compare-baseline.py.
# Since Spec S10 (R4; D-211) it also checks the budgets line of memory
# (memoria_comprobar.py: at most one, consistent), which every test-*.sh
# drops from its failure patterns with sin_presupuestos.
time_ok() { python3 "$ROOT/scripts/time_comprobar.py" "$1" "$2" && python3 "$ROOT/scripts/memoria_comprobar.py" "$1"; }

# Spec S10, R4 (D-211): stdin without the budgets line of memory, the only
# «memoria: » line that is not a failure.
sin_presupuestos() { grep -av '^memoria: presupuestos pool=' || true; }

# Spec H8, R5 (decision 4 of its review): the VNC server of a VM has no
# password, so every script that enables it writes RemoteDisplay.vnc.ip =
# "127.0.0.1" with RemoteDisplay.vnc.enabled and, before sending keys, checks
# with this function that the port listens only on 127.0.0.1. Prints the
# listening sockets of the port (netstat; lsof does not show the socket of
# vmware-vmx without privileges) and returns 0 only if there is at least one
# and every one is 127.0.0.1.<port>.
# No pipes (H9 maintenance between R2 and R3 of H9a): with pipefail, the old
# «! echo | awk | grep -qv» turned a SIGPIPE of awk (status 141) into success.
# Now only a grep -v that ran and found no other address (status 1) means
# local; a failure of netstat or grep (status 2) means not local.
vnc_solo_local() {
    local port=$1 tabla escucha rc=0
    tabla=$(netstat -an -p tcp 2>/dev/null) || return 1
    escucha=$(grep -E "[.:]$port[[:space:]].*LISTEN" <<< "$tabla") || true
    echo "$escucha"
    [ -n "$escucha" ] || return 1
    # The fourth column of «netstat -an» on macOS is the local address.
    grep -qvE "^[^[:space:]]+([[:space:]]+[^[:space:]]+){2}[[:space:]]+127\.0\.0\.1\.$port[[:space:]]" <<< "$escucha" || rc=$?
    [ "$rc" -eq 1 ]
}

# True if FILE has a line that matches the extended REGEX (BUG-015).
# grep reads the file itself: with pipefail, «tr -d '\r' < FILE | grep -q»
# returns 141 when grep stops at the first match and tr gets SIGPIPE on a log
# larger than the pipe buffer, so a marker that is present looked absent.
# The patterns are anchored at the start, so the CR at the end does not
# matter. A missing file is false. Usage: log_contiene REGEX FILE
log_contiene() { grep -aqE "$1" "$2" 2>/dev/null; }
