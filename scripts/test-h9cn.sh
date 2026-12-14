#!/usr/bin/env bash
# Integration test of the native image h9cn (Spec H9, «H9c», R3; D-101,
# D-318, precision of 11 December 2026; D-333; A and B): the native client
# h9cnc writes cases a to f on the FAT16 volume of the disk in boot 1 and
# reads them back in boot 2 (scripts/h9c_correr.sh h9cn), and its manifest,
# after the map, is contrasted with the ArcaOS oracle (scripts/h9c.py
# nativo).
#
# In B, after its own run, the script contrasts the three manifests of
# os2sel4: A native = B native (scripts/h9c.py iguales, each boot) and B
# native = B OS/2 after the map (scripts/h9c.py nativo --os2-1 --os2-2), with
# the latest runs of out/corridas/h9cn/*-A-plantilla and
# out/corridas/h9c/*-B-plantilla (scripts/ci.sh --run runs A before B, and h9c
# before h9cn). The result goes to contraste-os2sel4.txt of the run.
#
# Usage: scripts/test-h9cn.sh A|B
# Requires the image of scripts/build.sh A|B h9cn. Exits with 0 if every
# check passed.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = A ] || [ "$CONFIG" = B ] || die "uso: scripts/test-h9cn.sh A|B"
RC=0
"$ROOT/scripts/h9c_correr.sh" h9cn "$CONFIG" plantilla || RC=1
if [ "$CONFIG" = B ]; then
    ultima() { ls -d "$ROOT"/out/corridas/"$1"/*-"$2"-plantilla 2>/dev/null | sort | tail -1; }
    NB=$(ultima h9cn B)
    NA=$(ultima h9cn A)
    OB=$(ultima h9c B)
    if [ -z "$NA" ] || [ -z "$OB" ]; then
        echo "test-h9cn: falta la corrida nativa de A o la OS/2 de B; no se contrastan los tres manifiestos"
        RC=1
    else
        {
            echo "== contraste de los manifiestos de os2sel4"
            echo "nativo A: ${NA#"$ROOT"/}"
            echo "nativo B: ${NB#"$ROOT"/}"
            echo "OS/2 B:   ${OB#"$ROOT"/}"
            for N in 1 2; do
                python3 -I "$ROOT/scripts/h9c.py" iguales --a "$NA/serial-$N.log" --b "$NB/serial-$N.log" || echo "rc=1"
            done
            python3 -I "$ROOT/scripts/h9c.py" nativo --arranque1 "$NB/serial-1.log" --arranque2 "$NB/serial-2.log" \
                --os2-1 "$OB/com1-1.log" --os2-2 "$OB/com1-2.log" || echo "rc=1"
            # The three disks after boot 2 (scripts/h9c_correr.sh keeps each one).
            echo "imágenes tras el arranque 2:"
            for d in "$NA" "$NB" "$OB"; do
                grep ' despues-2 ' "$d/sha256-imagenes.txt" | cut -d' ' -f3
            done | sort | uniq -c
        } > "$NB/contraste-os2sel4.txt"
        cat "$NB/contraste-os2sel4.txt"
        grep -aqE '^(FALLA|rc=1)' "$NB/contraste-os2sel4.txt" && RC=1
    fi
fi
exit "$RC"
