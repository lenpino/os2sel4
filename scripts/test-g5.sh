#!/usr/bin/env bash
# G5 (D-356) in A or B, on macOS: the times of h9cm before and after a change
# of the servers, in alternating pairs, with the control of the image of
# before against itself in the same rounds. The rule is in scripts/g5.py.
#
# Usage: scripts/test-g5.sh A|B BEFORE_IMAGE [ROUNDS]
#   BEFORE_IMAGE  the folder out/<config>-h9cm of another working copy, built
#                 with the sources of before. It is only read.
#   ROUNDS        10 by default, as D-356 says; four boots each.
#
# Requires the image of scripts/build.sh A|B h9cm. The image of before is
# booted by a copy of it, in out/g5/, so both are run by the same scripts. All
# the boots must leave the same disk. Exits as scripts/g5.py: 0 passes, 1
# fails, 2 inconclusive.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = A ] || [ "$CONFIG" = B ] || die "uso: scripts/test-g5.sh A|B IMAGEN_ANTES [rondas]"
BEFORE=${2:-}
[ -f "$BEFORE/roottask.elf" ] || die "falta la imagen de antes: «$BEFORE»"
ROUNDS=${3:-10}
[[ "$ROUNDS" =~ ^[1-9][0-9]*$ ]] || die "rondas inválidas: $ROUNDS"
in_container && die "test-g5.sh corre en macOS"

IMG="$ROOT/out/$CONFIG-h9cm"
STORE="$ROOT/out/g5/$CONFIG"
OUT="$ROOT/out/corridas/g5/$(date +%Y-%m-%dT%H%M%S)-$CONFIG"
FILES=(kernel.elf32 roottask.elf)
[ "$CONFIG" = B ] && FILES+=(os2sel4.iso)
mkdir -p "$OUT" "$STORE/antes" "$STORE/despues"
for f in "${FILES[@]}"; do
    cp "$BEFORE/$f" "$STORE/antes/$f"
    cp "$IMG/$f" "$STORE/despues/$f"
done
cmp -s "$STORE/antes/roottask.elf" "$STORE/despues/roottask.elf" && die "las dos imágenes son iguales"
(cd "$STORE" && shasum -a 256 antes/* despues/*) > "$OUT/imagenes.txt"
put() { local f; for f in "${FILES[@]}"; do cp "$STORE/$1/$f" "$IMG/$f"; done; }
trap 'put despues' EXIT

# one KIND IMAGE ROUND
one() {
    local dir
    put "$2"
    "$ROOT/scripts/test-h9cm.sh" "$CONFIG" 1 > "$OUT/$1-$3.txt" 2>&1 || die "falló $1, ronda $3: $OUT/$1-$3.txt"
    dir=$(sed -n 's/^test-h9cm: corrida guardada en \(.*\) (rc=0)$/\1/p' "$OUT/$1-$3.txt")
    cp "$ROOT/$dir/resumen.json" "$OUT/$1-$3.json"
    cut -d' ' -f2 "$ROOT/$dir/sha256-imagenes.txt" >> "$OUT/discos.txt"
    echo "test-g5: ronda $3 de $ROUNDS: $1"
}

for k in $(seq 1 "$ROUNDS"); do
    k=$(printf '%02d' "$k")
    # The order changes with each round, so that a drift of the machine does not fall on one side only.
    if [ $((10#$k % 2)) -eq 1 ]; then
        one antes antes "$k"; one despues despues "$k"; one control1 antes "$k"; one control2 antes "$k"
    else
        one control2 antes "$k"; one control1 antes "$k"; one despues despues "$k"; one antes antes "$k"
    fi
done
[ "$(sort -u "$OUT/discos.txt" | wc -l)" -eq 1 ] || die "los discos de los arranques difieren: $OUT/discos.txt"
RC=0
python3 -I "$ROOT/scripts/g5.py" juzgar "$OUT" > "$OUT/resumen.txt" || RC=$?
cat "$OUT/resumen.txt"
echo "test-g5: ${OUT#"$ROOT"/} (rc=$RC)"
exit "$RC"
