#!/usr/bin/env bash
# Line input of the console with DosRead (Spec H10, H10c; D-347, 9): the
# rules, the provisional limit, Ctrl+Z, other control characters,
# arbitration, ownership, the rights of the handles and redirected input
# with H10C.EXE, the contrast of H10LEE.EXE of R1 with ArcaOS, and H10SH.EXE
# reading its commands, in B (test/h10c/README.md). Keys by the VNC of the VM
# on 127.0.0.1.
#
# Usage: scripts/test-h10c.sh B
# Requires scripts/build.sh B h10c. Run by scripts/ci.sh --run in B since the
# maintenance after H10c (an explicit exception, Spec H10, «Maintenance after
# H10c», item 1).

set -euo pipefail
source "$(dirname "$0")/common.sh"

[ "${1:-}" = B ] || die "uso: scripts/test-h10c.sh B (la imagen h10c necesita VT-x)"
exec "$ROOT/scripts/h10c_correr.sh" h10c B
