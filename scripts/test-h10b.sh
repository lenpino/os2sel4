#!/usr/bin/env bash
# Contrast test of the OS/2 image h10b (Spec H10, H10b; D-344, 7, and its
# precisions of 18 December 2026; B only): H10B.EXE runs H10DIR.EXE,
# H10FIND.EXE and H10EXEC.EXE of H10 R1, the same binaries, from C:\H10R1 on
# the FAT16 volume, and scripts/h10b_contrastar.py contrasts their lines
# (COM1) with the outputs of ArcaOS (docs/investigacion/h10/2026-12-17-r1/
# arcaos/salida/). Every difference must be classified in
# test/h10b/diferencias.toml; a skipped case never counts as contrasted.
#
# Usage: scripts/test-h10b.sh B
# Requires the image of scripts/build.sh B h10b and the probes of
# scripts/s0-build.sh. Exits with 0 if the run ended and every difference is
# classified. Run by scripts/ci.sh --run in B since the maintenance after
# H10b (an explicit exception, Spec H10, closing of H10b).

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba h10b solo existe en B (use: scripts/test-h10b.sh B)"
exec "$ROOT/scripts/h10b_correr.sh" B
