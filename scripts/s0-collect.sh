#!/usr/bin/env bash
# Collection of the S0 outputs (Spec S0, R4; D-161).
# Usage: scripts/s0-collect.sh <date>   (YYYY-MM-DD, the day of the run; a
#        second collection of the same day takes a letter: YYYY-MM-DDb)
# Copies $S0_SHARED/S0/OUT/*.TXT (scripts/s0-env.sh) unchanged to
# docs/investigacion/s0/<date>/ and writes RECOLECCION.txt there with the
# date (the probes do not write it: S0, implementation decision 1). For
# every output of a dual probe (one with test/s0/<probe>/reglas.txt) it
# writes the normalized reference test/fixtures/s0/<PROBE>[-<VARIANT>].txt
# with scripts/s0-compare.py; an output with several runs of its probe (the
# ArcaOS-only variants that run others with DosExecPgm, such as HILOS-PADRE
# and TLM-PADRE, D-160) gets no reference, because it is not dual and
# --normalizar needs --ocurrencia (Spec S10, R6). Raw outputs (*.BIN, such as CRLF-HELLO.BIN)
# are copied too, with their bytes in hexadecimal in <name>.BIN.hex (S0,
# implementation decision 11). Group E: if $S0_SHARED/S0/DLLSCAN/ exists, its
# aggregated summary (scripts/s0-dllscan.py) goes to DLLSCAN-RESUMEN.txt;
# the DLLs themselves are never copied (D-162); if DLLSCAN/DOSCALL1.DLL exists,
# its ordinals by entry type go to DOSCALL1-ORDINALES.txt (Spec S0, R7b;
# D-178: DOSCALL1 implements what programs import as DOSCALLS). If EXEPK1.EXE
# or EXEPK2.EXE
# exist (or EXEPKG1.EXE and EXEPKG2.EXE, the 64 KB variant), they and the
# uncompressed EXEPACK.EXE and EXEPAKG.EXE go to test/fixtures/s0/exepack/
# (D-44). It
# refuses to overwrite an existing date.

set -euo pipefail
source "$(dirname "$0")/common.sh"
source "$(dirname "$0")/s0-env.sh"

FECHA=${1:-}
[[ "$FECHA" =~ ^[0-9]{4}-[0-9]{2}-[0-9]{2}[a-z]?$ ]] || die "uso: scripts/s0-collect.sh AAAA-MM-DD[letra]"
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

if [ -e "$S0_SHARED/S0/DLLSCAN" ] && [ ! -d "$S0_SHARED/S0/DLLSCAN" ]; then
    die "$S0_SHARED/S0/DLLSCAN no es una carpeta (corra de nuevo S0.CMD E con el S0.CMD actual)"
fi
if [ -d "$S0_SHARED/S0/DLLSCAN" ]; then
    python3 "$ROOT/scripts/s0-dllscan.py" "$S0_SHARED/S0/DLLSCAN" > "$DESTINO/DLLSCAN-RESUMEN.txt"
    echo "resumen=DLLSCAN-RESUMEN.txt" >> "$DESTINO/RECOLECCION.txt"
    echo "s0-collect: resumen de DLLSCAN en docs/investigacion/s0/$FECHA/DLLSCAN-RESUMEN.txt"
    shopt -s nocaseglob
    doscall1=("$S0_SHARED/S0/DLLSCAN"/DOSCALL1.DLL)
    shopt -u nocaseglob
    if [ ${#doscall1[@]} -gt 0 ]; then
        python3 "$ROOT/scripts/s0-dllscan.py" --ordinales "${doscall1[0]}" > "$DESTINO/DOSCALL1-ORDINALES.txt"
        echo "ordinales=DOSCALL1-ORDINALES.txt" >> "$DESTINO/RECOLECCION.txt"
        echo "s0-collect: ordinales de DOSCALL1.DLL en docs/investigacion/s0/$FECHA/DOSCALL1-ORDINALES.txt"
    fi
fi
shopt -s nocaseglob
exepack=("$S0_SHARED/S0"/EXEPK[12].EXE "$S0_SHARED/S0"/EXEPKG[12].EXE)
shopt -u nocaseglob
if [ ${#exepack[@]} -gt 0 ]; then
    mkdir -p "$FIXTURES/exepack"
    originales=("$S0_SHARED/S0/EXEPACK.EXE")
    [ -f "$S0_SHARED/S0/EXEPAKG.EXE" ] && originales+=("$S0_SHARED/S0/EXEPAKG.EXE")
    for f in "${originales[@]}" "${exepack[@]}"; do
        cp "$f" "$FIXTURES/exepack/$(basename "$f" | tr '[:lower:]' '[:upper:]')"
        echo "fixture=exepack/$(basename "$f") bytes=$(wc -c < "$f" | tr -d ' ')" >> "$DESTINO/RECOLECCION.txt"
    done
    echo "s0-collect: fixtures de EXEPACK en test/fixtures/s0/exepack/"
fi

refs=0
for f in "${salidas[@]}"; do
    f="$DESTINO/$(basename "$f")"
    base=$(basename "$f")
    stem=$(echo "${base%.*}" | tr '[:lower:]' '[:upper:]')
    sonda=${stem%%-*}
    variante=
    [ "$stem" != "$sonda" ] && variante=${stem#*-}
    [ -f "$ROOT/test/s0/$(echo "$sonda" | tr '[:upper:]' '[:lower:]')/reglas.txt" ] || continue
    if [ "$(grep -ac "^S0 $sonda.cabecera " "$f" || true)" -gt 1 ]; then
        echo "s0-collect: $base tiene varias corridas de $sonda: sin referencia (variante solo de ArcaOS)"
        continue
    fi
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
