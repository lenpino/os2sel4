#!/usr/bin/env bash
# Test of the image h10t (Spec H10, H10e, sections 3 and 4; D-350; B only):
# H10T.EXE runs H10SH.EXE, the binary that ran in ArcaOS, with the session S1
# of H10 R1 and the sessions S2 and S3 of os2sel4, on the FAT16 volume
# (test/h10t/README.md). scripts/h10t.py contrasts S1 with SH.TXT of R1, with
# the expected differences E1, E2 and E3 only, and S2 and S3 with their
# expected transcripts; the host checker runs on the image after each boot.
#
# Usage: scripts/test-h10t.sh B
# Requires the image of scripts/build.sh B h10t, the probes of
# scripts/s0-build.sh and H10SH.EXE of scripts/guest.sh. Exits with 0 if both
# boots ended and every check passed. Run by scripts/ci.sh --run in B, an
# explicit exception (D-350, 5).

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba h10t solo existe en B (use: scripts/test-h10t.sh B)"
exec "$ROOT/scripts/h10t_correr.sh" B
