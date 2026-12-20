#!/usr/bin/env bash
# The integrated test of H10b (Spec H10, H10b; D-344, 7; B only): two boots
# of the image h10bi over the disk whose subdirectories ArcaOS prepared, and
# the checks of scripts/h10bi.py (test/h10bi/README.md).
#
# Usage: scripts/test-h10bi.sh B [ORIGEN]
# ORIGEN is the disk prepared in ArcaOS; by default
# out/discos-h10bi/arcaos/e.img, the one of the session. To try the image
# before the session, pass the disk of «scripts/h10bi.py simular». Requires
# the image of scripts/build.sh B h10bi. Not part of scripts/ci.sh.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
ORIGEN=${2:-$ROOT/out/discos-h10bi/arcaos/e.img}
[ "$CONFIG" = B ] || die "la prueba h10bi solo existe en B (use: scripts/test-h10bi.sh B [ORIGEN])"
[ -f "$ORIGEN" ] || die "falta el disco preparado en ArcaOS, $ORIGEN (test/h10bi/README.md)"
exec "$ROOT/scripts/h10bi_correr.sh" B "$ORIGEN"
