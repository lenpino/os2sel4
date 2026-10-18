#!/usr/bin/env bash
# Builds the S0 probes (Spec S0, R1; D-159) with the pinned Open Watcom of
# the container: the LX modules go to out/s0/ and, run from macOS, they are
# copied with S0.CMD to $S0_SHARED/S0/ (scripts/s0-env.sh).
# Usage: scripts/s0-build.sh
# The compilation runs in the container; the copy, on macOS.

set -euo pipefail
source "$(dirname "$0")/common.sh"
source "$(dirname "$0")/s0-env.sh"

OUT="$ROOT/out/s0"
S0="$ROOT/test/s0"

if ! in_container; then
    container_run scripts/s0-build.sh
    mkdir -p "$S0_SHARED/S0/OUT"
    shopt -s nullglob
    lx=("$OUT"/*.EXE "$OUT"/*.DLL)
    [ ${#lx[@]} -eq 0 ] || cp "${lx[@]}" "$S0_SHARED/S0/"
    # CMD.EXE and REXX expect CR LF line ends.
    sed 's/$/\r/' "$S0/S0.CMD" > "$S0_SHARED/S0/S0.CMD"
    echo "s0: sondas copiadas a $S0_SHARED/S0/"
    exit 0
fi

OBJ="$OUT/obj"
WCC="wcc386 -q -bt=os2 -zl -s -ox -wx -we -i=$S0/lib"
WASM="wasm -q"

rm -rf "$OUT"
mkdir -p "$OBJ"

# Output library.
$WCC -fo="$OBJ/s0.o" "$S0/lib/s0.c"
$WASM -fo="$OBJ/cpu.o" "$S0/lib/cpu.asm"
$WASM -fo="$OBJ/inicio.o" "$S0/lib/inicio.asm"
LIB="file $OBJ/s0.o
file $OBJ/cpu.o"

# cc <source>: compiles a C file to out/s0/obj/<name>.o.
cc() { $WCC -fo="$OBJ/$(basename "${1%.c}").o" "$1"; }
# as <source> [wasm options]: assembles to out/s0/obj/<name>.o.
as() { local f=$1; shift; $WASM "$@" -fo="$OBJ/$(basename "${f%.asm}").o" "$f"; }

# link <name> <system> <directives...>: links out/s0/<name> with the imports
# of lib/doscalls.lnk (wlink keeps only the referenced ones).
link() {
    local name=$1 system=$2; shift 2
    {
        echo "system $system"
        echo "option quiet"
        echo "name $OUT/$name"
        printf '%s\n' "$@"
        echo "@$S0/lib/doscalls.lnk"
    } > "$OBJ/${name%.*}.lnk"
    wlink @"$OBJ/${name%.*}.lnk"
}

# exe_c <NAME.EXE> <objects...>: C probe on lib/inicio.asm.
exe_c() {
    local name=$1; shift
    local files=()
    for o in "$@"; do files+=("file $OBJ/$o"); done
    link "$name" os2v2 "file $OBJ/inicio.o" "${files[@]}" "$LIB"
}

# DLL options of the guest (scripts/guest.sh): internal relocations, so that
# the loader can place the DLL anywhere; no shared objects (D-148).
DLL_OPTS="option internalrelocs
option togglerelocs"

# Template: built as a check of the library, not run by S0.CMD.
cc "$S0/plantilla/plantilla.c"
exe_c PLANTILL.EXE plantilla.o
mv "$OUT/PLANTILL.EXE" "$OBJ/"

echo "s0: LX en out/s0/"
