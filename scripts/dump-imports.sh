#!/usr/bin/env bash
# Builds hello.exe and dumps its imports (Spec S1, R9; D-39, D-44).
# Usage: scripts/dump-imports.sh [--check]
#   (no options)    updates test/fixtures/hello.exe and hello.imports.txt.
#   --check         builds and dumps into out/guest/ and compares with the
#                   versioned fixtures, without modifying them (R10).
# Runs in the container; from macOS it re-runs itself there automatically.

set -euo pipefail
source "$(dirname "$0")/common.sh"
container_exec "$0" "$@"

CHECK=0
case "${1:-}" in
    "") ;;
    --check) CHECK=1 ;;
    *) die "opción desconocida «$1»" ;;
esac

WORK="$ROOT/out/guest/hello"
FIXTURES="$ROOT/test/fixtures"
rm -rf "$WORK"
mkdir -p "$WORK"

# 32-bit LX for OS/2 with the default Open Watcom options.
(cd "$WORK" && wcl386 -q -bt=os2 -l=os2v2 -fe=hello.exe "$ROOT/guest/hello/hello.c")
python3 "$ROOT/tools/lxdump/lxdump.py" "$WORK/hello.exe" > "$WORK/hello.imports.txt"

if [ "$CHECK" = 1 ]; then
    cmp "$WORK/hello.exe" "$FIXTURES/hello.exe"
    diff -u "$FIXTURES/hello.imports.txt" "$WORK/hello.imports.txt"
    echo "dump-imports: hello.exe y su volcado coinciden con los fixtures"
    exit 0
fi

cp "$WORK/hello.exe" "$WORK/hello.imports.txt" "$FIXTURES/"
cat "$FIXTURES/hello.imports.txt"

# Comparison with the expected S1 list. The differences define the minimal
# S2 map (D-39).
echo
echo "Comparación con la lista esperada de S1:"
for expected in "DOSCALLS.282 DosWrite" "DOSCALLS.234 DosExit" "DOSCALLS.348 DosQuerySysInfo"; do
    set -- $expected
    if grep -qx "$1" "$FIXTURES/hello.imports.txt"; then
        echo "  presente  $1 ($2)"
    else
        echo "  AUSENTE   $1 ($2)"
    fi
done
grep -v '^#' "$FIXTURES/hello.imports.txt" \
    | grep -vx -e DOSCALLS.282 -e DOSCALLS.234 -e DOSCALLS.348 \
    | sed 's/^/  adicional /' || true
