#!/usr/bin/env bash
# Builds count.c outside the repository and prints its tables (Spec SC, «Evidence»).
# Usage: docs/investigacion/lfs-pfs/2026-12-27-conteo/run.sh   (needs out/gen)
set -euo pipefail
R=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
D=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
# A copy of fat16.c whose crecer starts its first search at count_hint; with
# count_hint = 2 it is the original.
sed -e 's/^#include "fat16.h"$/&\
extern uint32_t count_hint;/' \
    -e 's/for (i = 0, c = 2; i < m; i++, c++) {/for (i = 0, c = count_hint; i < m; i++, c++) {/' \
    "$R/lib/files/fat16.c" > "$T/fat16_copy.c"
[ "$(grep -c count_hint "$T/fat16_copy.c")" = 2 ] || { echo "fat16.c changed: review run.sh" >&2; exit 1; }
L="$R/lib"
cc -std=c11 -O1 -Wall -Wextra -DTEMPLATE="\"$R/test/fixtures/h9/plantilla\"" -I"$L/files" -I"$L/objref" \
    -I"$R/roottask" -I"$R/out/gen/include" -I"$L/bloques" -o "$T/count" "$D/count.c" "$T/fat16_copy.c" \
    "$L/files/files.c" "$L/objref/objref.c" "$L/bloques/bloques.c" "$L/bloques/particion.c"
echo "commit $(git -C "$R" rev-parse HEAD); lib/ $(git -C "$R" diff --quiet HEAD -- lib && echo unchanged || echo modified)"
"$T/count"
