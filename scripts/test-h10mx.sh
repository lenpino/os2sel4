#!/usr/bin/env bash
# Contrast test of the OS/2 image h10mx (Spec H10, «Maintenance after H10c»,
# item 3; D-203, precisions of 21 and 22 December 2026; B only): H10MX.EXE
# runs H10EXE2.EXE and H10EXE3M.EXE of the ArcaOS sessions before H10c from
# C:\H10PC on the FAT16 volume, and then its own cases of the search and the
# load of an EXE and of DosQueryHType. scripts/h10mx_contrastar.py contrasts
# the lines of the probes (COM1) with EXE2.TXT and EXE3.TXT and checks the
# lines of H10MX.EXE against fixed values. Every difference must be
# classified in test/h10mx/diferencias.toml; a skipped case never counts as
# contrasted.
#
# Usage: scripts/test-h10mx.sh B
# Requires the image of scripts/build.sh B h10mx and the probes of
# scripts/s0-build.sh. Exits with 0 if the run ended, every difference is
# classified and every fixed value is the expected one. Not run by
# scripts/ci.sh (the maintenance after H10c changes scripts/ci.sh only in
# its item 1).

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba h10mx solo existe en B (use: scripts/test-h10mx.sh B)"
exec "$ROOT/scripts/h10mx_correr.sh" B
