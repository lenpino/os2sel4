#!/usr/bin/env bash
# Integration test of the OS/2 image h9c (Spec H9, «H9c», R3; D-318,
# precision of 11 December 2026; D-333; D-334; B only), through
# scripts/h9c_correr.sh:
#   1. the H9 template, two boots: H9CR3.EXE runs H9COS2.EXE (boot 1 writes
#      cases a to f, boot 2 reads them back, case v); the manifest is
#      contrasted with the ArcaOS oracle of H9c R1 (scripts/h9c.py os2);
#   2. disk W: the DosWrite cases end to end (item 3 of R3) and the os2sel4
#      side of the slack probe (scripts/h9c.py w);
#   3. disk X: a DosWrite over a corrupt chain (26), the image unchanged.
# After every boot the host checker and the content of the files
# (scripts/h9c.py imagen). The images stay in out/discos-h9c/ for CHKDSK.
#
# Usage: scripts/test-h9c.sh B
# Requires the image of scripts/build.sh B h9c. Exits with 0 if every check
# passed.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba h9c solo existe en B (use: scripts/test-h9c.sh B)"
RC=0
for DISCO in plantilla w x; do
    "$ROOT/scripts/h9c_correr.sh" h9c B "$DISCO" || RC=1
done
exit "$RC"
