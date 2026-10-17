#!/usr/bin/env bash
# Attaches gdb-multiarch to the QEMU stub of configuration A (Spec S1, R8).
# Usage: scripts/gdb-A.sh [extra gdb arguments]
# First, on macOS: scripts/run-qemu.sh --gdb (stub on port 1234).
# Runs in the container; from macOS it re-runs itself there automatically.
# Loads the symbols of the kernel and the root task from out/A/.

set -euo pipefail
source "$(dirname "$0")/common.sh"
container_exec "$0" "$@"

IMG="$ROOT/out/A"
[ -f "$IMG/kernel.elf" ] && [ -f "$IMG/roottask.elf" ] \
    || die "faltan imágenes en out/A; ejecute scripts/build.sh A"

exec gdb-multiarch -q \
    -ex "set pagination off" \
    -ex "set architecture i386:x86-64" \
    -ex "file $IMG/kernel.elf" \
    -ex "add-symbol-file $IMG/roottask.elf" \
    -ex "target remote host.docker.internal:1234" \
    "$@"
