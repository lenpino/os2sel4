#!/usr/bin/env bash
# The contrast of Spec H10, H10d, section 6, with ArcaOS (d3, steps 2 and 3):
# the image h10ds, whose launcher H10DS.EXE starts H10SIG2.EXE, H10SIG3.EXE
# and H10SH.EXE with the bytes that ran in ArcaOS (test/h10ds/README.md). B
# only; the keys by the VNC of the VM on 127.0.0.1, after each instruction of
# the probes. scripts/h10ds.py contrasts the records with SIG2.TXT and
# SIG3.TXT.
#
# Usage: scripts/test-h10ds.sh B
# Requires scripts/build.sh B h10ds. scripts/ci.sh does not run it.

set -euo pipefail
source "$(dirname "$0")/common.sh"

case "${1:-}" in B) ;; *) die "uso: scripts/test-h10ds.sh B" ;; esac
exec "$ROOT/scripts/h10c_correr.sh" h10ds "$1"
