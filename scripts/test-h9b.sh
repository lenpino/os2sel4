#!/usr/bin/env bash
# Integration test of the OS/2 image h9b (Spec H9, «H9b», R3; D-332, 1 and 8;
# B only): H9BOS2.EXE reads the FAT16 volume of the disk as E: through the
# facade, and its manifest (COM1) is contrasted with the ArcaOS oracle of
# H9b R1 (scripts/h9b_contrastar.py os2), except the expected difference of
# case 5 and ulAction of the failed opens. The disk is rebuilt from the
# template and must not change (scripts/h9b_correr.sh).
#
# Usage: scripts/test-h9b.sh B
# Requires the image of scripts/build.sh B h9b. Exits with 0 if every check
# passed.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba h9b solo existe en B (use: scripts/test-h9b.sh B)"
exec "$ROOT/scripts/h9b_correr.sh" h9b B
