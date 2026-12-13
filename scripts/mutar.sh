#!/usr/bin/env bash
# Mutation testing of N2 (Spec SQ, R6; D-233): scripts/mutar.py over the
# critical modules (servers/memory, monitor/paginacion.c, lib/os2mem,
# lib/os2sem, lib/os2term, lib/files (the LFS and the PFS of ram and bootfs
# since Spec H7, R1), lib/textses (Spec H6, R4),
# monitor/ldt.c (Spec H6b, R8), the thread exit sequence of lib/os2exec and,
# since Spec H7 (R2), lib/os2hijos and lib/os2bloque and (R4) lib/pipes,
# since Spec H8 (R2) lib/consola, since Spec H9 (H9a, R2) lib/bloques and
# (H9b, R2) lib/files/fat16.c, and since the maintenance after H9b the ATA PIO
# backend, servers/files/arch/x86_64/ata_pio.c).
# Writes out/calidad/mutacion.json and .txt with the score and the surviving
# mutants; it only measures. The mutants run in copies of the tree under
# out/mutantes/.
# Takes several minutes; it is not part of scripts/ci.sh.
# Usage: scripts/mutar.sh [--max-por-modulo N] [--jobs N] [--solo MODULO]
# Runs in the container; from macOS it re-runs itself there automatically.

set -euo pipefail
source "$(dirname "$0")/common.sh"
container_exec "$0" "$@"

cd "$ROOT"
mkdir -p out/calidad
exec python3 -I "$ROOT/scripts/mutar.py" "$@"
