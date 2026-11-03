#!/usr/bin/env bash
# Architecture rules of N1 (Spec SQ, R4; D-230, D-232): checks
# docs/reglas-arquitectura.toml against the CMakeLists.txt files and the
# sources. A finding without an exception fails; an exception without a
# finding also fails (the lists only shrink). Prints one line; the detail goes
# to out/calidad/arquitectura.txt. The checker is scripts/check_arquitectura.py.
# It only reads text, so it needs no build. Exits with 0 if every rule passes.
# Usage: scripts/check-arquitectura.sh [--list]
#   --list  prints every finding, ignoring the exceptions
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
exec python3 -I "$ROOT/scripts/check_arquitectura.py" "$MODE" "$ROOT/docs/reglas-arquitectura.toml" \
    "$ROOT/out/calidad/arquitectura.txt" "$ROOT"
