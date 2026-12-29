#!/usr/bin/env bash
# The native client of H10b (Spec H10, H10b; D-344, 7; D-101): subdirectories
# and enumeration through files.list, objects.open and io, without the
# facade, in A and B (test/h10bn/README.md).
#
# Usage: scripts/test-h10bn.sh A|B
# Requires the image of scripts/build.sh A|B h10bn and the probes of R1 in
# out/s0/h10/ (scripts/s0-build.sh), which the disk of scripts/h10b.py
# (disco-nativo) holds. Run A before B, so that B compares both manifests. Run by
# scripts/ci.sh --run in A and B since the maintenance after H10b (an
# explicit exception, Spec H10, closing of H10b).

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
case "$CONFIG" in A|B) ;; *) die "uso: scripts/test-h10bn.sh A|B" ;; esac
exec "$ROOT/scripts/h10bn_correr.sh" "$CONFIG"
