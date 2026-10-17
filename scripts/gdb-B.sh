#!/usr/bin/env bash
# Attaches gdb-multiarch to the VMware Fusion stub of configuration B
# (Spec S1, R8).
# Usage: scripts/gdb-B.sh [extra gdb arguments]
# First, on macOS: scripts/run-fusion.sh --gdb (guest64 stub on port 8864).
# Runs in the container; from macOS it re-runs itself there automatically.
# The Fusion stub debugs seL4 and the root task, not the guest code; for the
# guest the monitor logs will be used (D-21).

set -euo pipefail
source "$(dirname "$0")/common.sh"
container_exec "$0" "$@"

IMG="$ROOT/out/B"
[ -f "$IMG/kernel.elf" ] && [ -f "$IMG/roottask.elf" ] \
    || die "faltan imágenes en out/B; ejecute scripts/build.sh B"

exec gdb-multiarch -q \
    -ex "set pagination off" \
    -ex "set architecture i386:x86-64" \
    -ex "file $IMG/kernel.elf" \
    -ex "add-symbol-file $IMG/roottask.elf" \
    -ex "target remote host.docker.internal:8864" \
    "$@"
