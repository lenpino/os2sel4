#!/usr/bin/env bash
# Independent review of N3 (Spec SQ, R7; D-234): Codex over an isolated copy of
# the code, in read-only mode. Runs on macOS, where Codex is, not in the
# container. Does not commit. See scripts/revisar.py.
# Usage: scripts/revisar.sh [--agregar ARCHIVO]... [--sembrar] SPEC INICIAL FINAL PASADA [MODELO]
#   PASADA: mecanica | fondo | completo (the critical files whole, no diff)
set -euo pipefail
cd "$(dirname "$0")/.."
exec python3 -I scripts/revisar.py "$@"
