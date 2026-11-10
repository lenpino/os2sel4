#!/usr/bin/env bash
# Metrics of N2 (Spec SQ, R5; D-233, D-238): writes out/calidad/metricas.json
# (lines per component, binary sizes, exceptions and suppressions, cppcheck
# style findings, gcov coverage of the host tests, cost per thread and per
# space, mutation score). It only measures; no threshold fails. Needs the
# images and the host tests built (scripts/ci.sh builds them first). Takes a
# few minutes; it is not part of scripts/ci.sh.
# Usage: scripts/metricas.sh [--previous FILE] [--serial DIR] [--skip-coverage] [--skip-style]
# Runs in the container; from macOS it re-runs itself there automatically.

set -euo pipefail
source "$(dirname "$0")/common.sh"
container_exec "$0" "$@"

cd "$ROOT"
mkdir -p out/calidad
exec python3 -I "$ROOT/scripts/metricas.py" "$@"
