#!/usr/bin/env bash
# The contrast image of Spec SG (D-352; test/sg/image/README.md; B only): the
# cases of the probes SGR1.EXE and SGR3.EXE that belong to the finished
# rounds, compared with their output in ArcaOS.
#
# Usage: scripts/test-sg.sh B
# Requires the image of scripts/build.sh B sg. Exits with 0 if the run ended
# and every difference is classified in test/sg/image/diferencias.toml.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = B ] || die "la prueba sg solo existe en B (use: scripts/test-sg.sh B)"
exec "$ROOT/scripts/sg_correr.sh" B
