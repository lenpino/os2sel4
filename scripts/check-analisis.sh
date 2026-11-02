#!/usr/bin/env bash
# Static analysis of N1 (Spec SQ, R2; D-230, D-231, D-235, D-238): gcc
# -fanalyzer and cppcheck over the own code of the images and of the host
# tests. A finding that is not in the exception list fails; an exception that
# allows more findings than there are also fails (the lists only shrink).
# Prints one line per tool; the detail goes to out/calidad/<tool>.txt. The
# checker is scripts/check_analisis.py; the lists are
# scripts/fanalyzer-exceptions.txt and scripts/cppcheck-exceptions.txt, one
# line per file and check with its reason («path  check  count  # reason»).
# Needs the images and the host tests built (scripts/ci.sh builds them first).
# Exits with 0 if both tools pass.
# Usage: scripts/check-analisis.sh [--list]
#   --list  prints every finding in the format of the lists, ignoring them
# Runs in the container; from macOS it re-runs itself there automatically.

set -euo pipefail
source "$(dirname "$0")/common.sh"
container_exec "$0" "$@"

MODE=check
case "${1:-}" in
    "") ;;
    --list) MODE=list ;;
    *) die "opción desconocida «$1» (use --list u omítala)" ;;
esac

cd "$ROOT"
mkdir -p out/calidad
status=0
for tool in fanalyzer cppcheck; do
    python3 -I "$ROOT/scripts/check_analisis.py" "$MODE" "$tool" "$ROOT/scripts/$tool-exceptions.txt" \
        "$ROOT/out/calidad/$tool.txt" || status=1
done
exit $status
