#!/usr/bin/env bash
# The stop points P1 to P9 of Spec H10, H10d, section 5, level 2, and the
# counters of level 3 (d2, part 2 e), with the floating point of rule 9
# (part 2 f): the test image h10de and its guest H10DE.EXE
# (test/h10de/README.md). B only; the few real keys by the VNC of the VM on
# 127.0.0.1.
#
# Usage: scripts/test-h10de.sh B
# Requires scripts/build.sh B h10de. scripts/ci.sh --run runs it in B, an
# explicit exception of the maintenance before H10e (Spec H10, «Maintenance before H10e», section 2).

set -euo pipefail
source "$(dirname "$0")/common.sh"

case "${1:-}" in B) ;; *) die "uso: scripts/test-h10de.sh B" ;; esac
exec "$ROOT/scripts/h10c_correr.sh" h10de "$1"
