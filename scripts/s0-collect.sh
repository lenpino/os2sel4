#!/usr/bin/env bash
# Collection of the S0 outputs (Spec S0, R4; D-161).
# Usage: scripts/s0-collect.sh <date>   (YYYY-MM-DD, the day of the run)
# Copies $S0_SHARED/S0/OUT/*.TXT (scripts/s0-env.sh) unchanged to
# docs/investigacion/s0/<date>/ and writes RECOLECCION.txt there with the
# date (the probes do not write it: S0, implementation decision 1). For
# every output of a dual probe (one with test/s0/<probe>/reglas.txt) it
# writes the normalized reference test/fixtures/s0/<PROBE>[-<VARIANT>].txt
# with scripts/s0-compare.py. Raw outputs (*.BIN, such as CRLF-HELLO.BIN)
# are copied too, with their bytes in hexadecimal in <name>.BIN.hex (S0,
# implementation decision 11). It refuses to overwrite an existing date.

set -euo pipefail
source "$(dirname "$0")/common.sh"
source "$(dirname "$0")/s0-env.sh"

FECHA=${1:-}
[[ "$FECHA" =~ ^[0-9]{4}-[0-9]{2}-[0-9]{2}$ ]] || die "uso: scripts/s0-collect.sh AAAA-MM-DD"
ORIGEN="$S0_SHARED/S0/OUT"
DESTINO="$ROOT/docs/investigacion/s0/$FECHA"
FIXTURES="$ROOT/test/fixtures/s0"
[ -d "$ORIGEN" ] || die "no existe $ORIGEN (¿S0_SHARED?)"
[ -e "$DESTINO" ] && die "ya existe docs/investigacion/s0/$FECHA"

shopt -s nullglob nocaseglob
salidas=("$ORIGEN"/*.TXT)
crudas=("$ORIGEN"/*.BIN)
shopt -u nocaseglob
[ ${#salidas[@]} -gt 0 ] || die "no hay salidas en $ORIGEN"

mkdir -p "$DESTINO" "$FIXTURES"
cp "${salidas[@]}" "$DESTINO/"
for f in ${crudas[@]+"${crudas[@]}"}; do
    cp "$f" "$DESTINO/"
    od -An -tx1 -v "$f" | tr -s ' \n' ' ' | sed -e 's/^ //' -e 's/ $//' | tr '[:lower:]' '[:upper:]' \
        > "$DESTINO/$(basename "$f").hex"
    echo >> "$DESTINO/$(basename "$f").hex"
done
{
    echo "# Recolección de S0 (scripts/s0-collect.sh)"
    echo "fecha=$FECHA"
    echo "recolectada=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo "origen=$ORIGEN"
    for f in "${salidas[@]}"; do
        echo "salida=$(basename "$f") lineas=$(wc -l < "$f" | tr -d ' ')"
    done
    for f in ${crudas[@]+"${crudas[@]}"}; do
        echo "cruda=$(basename "$f") bytes=$(wc -c < "$f" | tr -d ' ') hex=$(basename "$f").hex"
    done
} > "$DESTINO/RECOLECCION.txt"

refs=0
for f in "${salidas[@]}"; do
    f="$DESTINO/$(basename "$f")"
    base=$(basename "$f")
    stem=$(echo "${base%.*}" | tr '[:lower:]' '[:upper:]')
    sonda=${stem%%-*}
    variante=
    [ "$stem" != "$sonda" ] && variante=${stem#*-}
    [ -f "$ROOT/test/s0/$(echo "$sonda" | tr '[:upper:]' '[:lower:]')/reglas.txt" ] || continue
    ref="$FIXTURES/$stem.txt"
    {
        echo "# Referencia normalizada de S0 (scripts/s0-collect.sh): $stem"
        echo "# Origen: docs/investigacion/s0/$FECHA/$base"
        grep -a -m1 "^S0 $sonda.cabecera " "$f" | tr -d '\r' | sed 's/^/# /' || true
        python3 "$ROOT/scripts/s0-compare.py" --normalizar ${variante:+--variante "$variante"} "$f"
    } > "$ref"
    echo "s0-collect: referencia test/fixtures/s0/$stem.txt"
    refs=$((refs + 1))
done
echo "s0-collect: ${#salidas[@]} salidas en docs/investigacion/s0/$FECHA, $refs referencias"
