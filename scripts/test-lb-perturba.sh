#!/usr/bin/env bash
# Criterion 2 of Spec SB (A, macOS): the time stamps of files do not disturb.
# It boots h9cm and h9cms (the same image with the stamps) in alternating
# order, one boot each time, and compares the median of every phase: none may
# be more than 2 % above the one without stamps.
#
# Usage: scripts/test-lb-perturba.sh [PAIRS]      5 pairs by default
#
# Requires the images of scripts/build.sh A h9cm and A h9cms. The summary goes to
# out/corridas/lb/<date and time>-A-perturba/. Exits with 0 if no phase is over
# 2 %.

set -euo pipefail
source "$(dirname "$0")/common.sh"

PAIRS=${1:-5}
[[ "$PAIRS" =~ ^[1-9][0-9]*$ ]] || die "pares inválidos: $PAIRS"
in_container && die "test-lb-perturba.sh corre en macOS"
OUT="$ROOT/out/corridas/lb/$(date +%Y-%m-%dT%H%M%S)-A-perturba"
mkdir -p "$OUT"

one() {
    local dir
    "$ROOT/scripts/test-h9cm.sh" A 1 plantilla "$1" > "$OUT/$1-$2.txt" || die "falló $1, par $2: $OUT/$1-$2.txt"
    dir=$(sed -n 's/^test-h9cm: corrida guardada en \(.*\) (rc=0)$/\1/p' "$OUT/$1-$2.txt")
    cp "$ROOT/$dir/resumen.json" "$OUT/$1-$2.json"
}

for k in $(seq 1 "$PAIRS"); do
    # The order changes with each pair, so that a drift of the machine does not fall on one side only.
    if [ $((k % 2)) -eq 1 ]; then one h9cm "$k"; one h9cms "$k"; else one h9cms "$k"; one h9cm "$k"; fi
done
RC=0
python3 -I "$ROOT/scripts/lb.py" perturba --sin "$OUT"/h9cm-*.json --con "$OUT"/h9cms-*.json | tee "$OUT/resumen.txt" || RC=1
echo "test-lb-perturba: ${OUT#"$ROOT"/} (rc=$RC)"
exit "$RC"
