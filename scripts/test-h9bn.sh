#!/usr/bin/env bash
# Integration test of the native image h9bn (Spec H9, «H9b», R3; D-332, 1 and
# 8; A and B): the native client h9bnc reads the FAT16 volume of the disk
# through objects.open and io.read, and its manifest (COM2), translated with
# the map, is contrasted with the ArcaOS oracle (scripts/h9b_contrastar.py
# nativo). The disk is rebuilt from the template and must not change
# (scripts/h9b_correr.sh). files and objects write the measurements of D-324.
#
# In B, after its own run, the script contrasts the three manifests of
# os2sel4 (scripts/h9b_contrastar.py todos): A native = B native, and B native
# = B OS/2 after the map, with the latest runs of out/corridas/h9bn/*-A and
# out/corridas/h9b/*-B (scripts/ci.sh --run runs A before B, and h9b before
# h9bn). The result goes to contraste.txt of the run.
#
# Usage: scripts/test-h9bn.sh A|B
# Requires the image of scripts/build.sh A|B h9bn. Exits with 0 if every check
# passed.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
[ "$CONFIG" = A ] || [ "$CONFIG" = B ] || die "uso: scripts/test-h9bn.sh A|B"
RC=0
"$ROOT/scripts/h9b_correr.sh" h9bn "$CONFIG" || RC=1
if [ "$CONFIG" = B ]; then
    ultima() { ls -d "$ROOT"/out/corridas/"$1"/*-"$2" 2>/dev/null | sort | tail -1; }
    NB=$(ultima h9bn B)
    NA=$(ultima h9bn A)
    OB=$(ultima h9b B)
    if [ -z "$NA" ] || [ -z "$OB" ]; then
        echo "test-h9bn: falta la corrida nativa de A o la OS/2 de B; no se contrastan los tres manifiestos"
        RC=1
    else
        {
            echo "== contraste de los manifiestos de os2sel4"
            echo "nativo A: ${NA#"$ROOT"/}"
            echo "nativo B: ${NB#"$ROOT"/}"
            echo "OS/2 B:   ${OB#"$ROOT"/}"
            python3 -I "$ROOT/scripts/h9b_contrastar.py" todos --os2-b "$OB/com1.log" \
                --nativo-a "$NA/serial.log" --nativo-b "$NB/serial.log" || echo "rc=1"
        } > "$NB/contraste.txt"
        cat "$NB/contraste.txt"
        grep -aqE '^(FALLA|rc=1)' "$NB/contraste.txt" && RC=1
    fi
fi
exit "$RC"
