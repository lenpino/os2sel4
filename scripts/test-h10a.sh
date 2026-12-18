#!/usr/bin/env bash
# Integration test of the OS/2 image h10a (Spec H10, H10a; D-343, 8; B only):
# H10A.EXE runs the programs of the FAT16 volume E: with DosExecPgm (two LX
# programs, a DLL of E: through LIBPATH, WTOUCH.EXE of N4, a writer, an
# invalid LX, a missing DLL and a read failure of the device), and
# scripts/h10a_comprobar.py checks its manifest (COM1). The disk is rebuilt
# at the start and must not change (scripts/h10a_correr.sh).
#
# Usage: scripts/test-h10a.sh B
# Requires the image of scripts/build.sh B h10a. Exits with 0 if every check
# passed.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba h10a solo existe en B (use: scripts/test-h10a.sh B)"
exec "$ROOT/scripts/h10a_correr.sh" B
