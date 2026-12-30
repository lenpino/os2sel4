#!/usr/bin/env bash
# Builds the guest of the OS/2 personality (Spec S6b, R5) in out/guest/ and
# checks with lxdump that no guest DLL breaks D-148.
#   DOSCALLS.DLL   generated stubs (public and private), trampoline,
#                  DOS_EXIT_STUB and, since S10 (R6), the local thread-local
#                  memory APIs (guest/doscalls/), base 0x1C000000
#   NLS.DLL        local DosQueryDBCSEnv (guest/nls/) and, since H6 (R2), the
#                  stub of the provisional NLS 5, base 0x1D000000
#   VIOCALLS.DLL and KBDCALLS.DLL: since H6b (R6), the generated USE16 shims
#                  of the 16-bit maps (D-274), bases 0x1D400000 and
#                  0x1D800000
#   TEXT32.DLL     generated stubs of the 32-bit console API (Spec H6, R7;
#                  D-268), base 0x1DC00000
#   TEXT32.LIB and OS2CHAR2.LIB: its import libraries, generated from the
#                  map with wlib and checked against it (D-268, D-270)
#   ECO.EXE        the demonstration program of the interactive console
#                  (guest/eco/, Spec H8, R5), linked against TEXT32.LIB
#   H6.EXE and H6ARCA.EXE: the acceptance program of hito 6 (guest/h6/,
#                  Spec H6, R8), linked against TEXT32.LIB for os2sel4 and
#                  against OS2CHAR2.LIB for ArcaOS; H6.imports.txt and
#                  H6ARCA.imports.txt are their import dumps (D-39)
#   INITFAIL.EXE, INITFAIL.DLL, NOEXIST.EXE, WNULO.EXE and WCERO.EXE: test
#                  guests of the S6b image (test/s6b/)
#   LIBERA.EXE     test guest of the S10 image (test/s10/)
#   HITO5.EXE and HITO5.DLL: the acceptance program of hito 5 (guest/hito5/,
#                  Spec H5, R0); no test image uses them yet
#   HITO5BM.EXE    its informative variant with the C runtime (Spec H5, R1)
#   H10SH.EXE      the command interpreter of H10 (guest/h10sh/, Spec H10,
#                  R1), with the C runtime; H10SH.imports.txt is its import
#                  dump (D-328). No image takes it yet
#   H10RT.EXE      an empty program with the same runtime, whose imports are
#                  the ones of the runtime start-up (scripts/h10_inventory.py)
#   out/tools/lxdump: lxdump with lib/lx, for the check
#   DOSCALLS.lxdump.txt: lxdump of DOSCALLS.DLL (Spec S10, R6b; ci.sh copies
#                  it next to the serial logs for compare-baseline.py)
#   out/s0/        the S0 probes (scripts/s0-build.sh); the S6b image takes
#                  ENTRADA and DLLENT from there (Spec S6b, E7)
# The link bases are not compatibility data: the registry of lib/os2exec
# decides the real address (D-70, D-148). Requires out/gen/ (stubgen).
# Usage: scripts/guest.sh
# Runs in the container; from macOS it re-runs itself there automatically.

set -euo pipefail
source "$(dirname "$0")/common.sh"
container_exec "$0" "$@"

GEN="$ROOT/out/gen"
OUT="$ROOT/out/guest"
TOOLS="$ROOT/out/tools"
WCC="wcc386 -q -bt=os2 -zl -s -ox"
DLL_OPTS="option quiet
option internalrelocs
option togglerelocs"

rm -rf "$OUT"
mkdir -p "$OUT" "$TOOLS"
gcc -std=c11 -O2 -Wall -Wextra -Werror -I"$ROOT/lib/lx" -o "$TOOLS/lxdump" "$ROOT/tools/lxdump/lxdump.c" "$ROOT/lib/lx/lx.c"

# DOSCALLS: no entry routine, so neither INITINSTANCE nor TERMINSTANCE.
wasm -q -fo="$OUT/doscalls_stubs.o" "$GEN/guest/doscalls_stubs.asm"
wasm -q -i="$ROOT/guest/doscalls" -fo="$OUT/trampolin.o" "$ROOT/guest/doscalls/trampolin.asm"
$WCC -fo="$OUT/tlm.o" "$ROOT/guest/doscalls/tlm.c"
wasm -q -fo="$OUT/flatsel.o" "$ROOT/guest/doscalls/flatsel.asm"
# Spec H7b, R1: 354 to 357, the dispatcher and the wrapper of DosExit (234).
$WCC -fo="$OUT/xcpt.o" "$ROOT/guest/doscalls/xcpt.c"
wasm -q -fo="$OUT/xcptasm.o" "$ROOT/guest/doscalls/xcptasm.asm"
$WCC -fo="$OUT/senales.o" "$ROOT/guest/doscalls/senales.c"   # Spec H7b, R4: 378
$WCC -wx -we -fo="$OUT/dirs.o" "$ROOT/guest/doscalls/dirs.c"   # Spec H10, H10b: 255, 264, 265, 274
$WCC -wx -we -fo="$OUT/searchp.o" "$ROOT/guest/doscalls/searchp.c"   # Spec H10, H10b: 228
# Spec SG, R2: 110, 223, 259 and 279, and the conversion module that os2 also uses.
$WCC -wx -we -I"$ROOT/lib/os2name" -I"$GEN/include" -fo="$OUT/fileman.o" "$ROOT/guest/doscalls/fileman.c"
$WCC -wx -we -I"$ROOT/lib/os2name" -I"$GEN/include" -fo="$OUT/os2stat.o" "$ROOT/lib/os2name/os2stat.c"
cat > "$OUT/doscalls.lnk" <<LNK
system os2v2_dll
$DLL_OPTS
option offset=0x1C000000
name $OUT/DOSCALLS.DLL
file $OUT/doscalls_stubs.o
file $OUT/trampolin.o
file $OUT/tlm.o
file $OUT/flatsel.o
file $OUT/xcpt.o
file $OUT/xcptasm.o
file $OUT/senales.o
file $OUT/dirs.o
file $OUT/searchp.o
file $OUT/fileman.o
file $OUT/os2stat.o
@$GEN/guest/doscalls_exports.lnk
@$ROOT/guest/doscalls/privadas.lnk
LNK
wlink @"$OUT/doscalls.lnk"
# Spec S10, R6b: the entries of DOSCALLS as text, for compare-baseline.py
# (the p0 lines of ENTRADA and DLLENT relative to DOS_TRAMPOLINE).
"$TOOLS/lxdump" "$OUT/DOSCALLS.DLL" > "$OUT/DOSCALLS.lxdump.txt"

# NLS: no entry routine either. Since H6 (R2) the map has a provisional entry
# of NLS, with its generated stub.
$WCC -fo="$OUT/nls.o" "$ROOT/guest/nls/nls.c"
wasm -q -fo="$OUT/nls_stubs.o" "$GEN/guest/nls_stubs.asm"
cat > "$OUT/nls.lnk" <<LNK
system os2v2_dll
$DLL_OPTS
option offset=0x1D000000
name $OUT/NLS.DLL
file $OUT/nls.o
file $OUT/nls_stubs.o
@$GEN/guest/nls_exports.lnk
LNK
wlink @"$OUT/nls.lnk"

# VIOCALLS and KBDCALLS (Spec H6b, R6; D-274): only the generated USE16
# shims, no entry routine. wlink makes their object 16:16_ALIAS and puts it
# on a 64 KB boundary (Spec H6b, section 1).
for m in VIOCALLS:0x1D400000 KBDCALLS:0x1D800000; do
    n=$(echo "${m%%:*}" | tr '[:upper:]' '[:lower:]')
    wasm -q -fo="$OUT/${n}_stubs.o" "$GEN/guest/${n}_stubs.asm"
    cat > "$OUT/${m%%:*}.lnk" <<LNK
system os2v2_dll
$DLL_OPTS
option offset=${m#*:}
name $OUT/${m%%:*}.DLL
file $OUT/${n}_stubs.o
@$GEN/guest/${n}_exports.lnk
LNK
    wlink @"$OUT/${m%%:*}.lnk"
done

# TEXT32 (Spec H6, R7; D-268): only the generated stubs, no entry routine.
wasm -q -fo="$OUT/text32_stubs.o" "$GEN/guest/text32_stubs.asm"
cat > "$OUT/text32.lnk" <<LNK
system os2v2_dll
$DLL_OPTS
option offset=0x1DC00000
name $OUT/TEXT32.DLL
file $OUT/text32_stubs.o
@$GEN/guest/text32_exports.lnk
LNK
wlink @"$OUT/text32.lnk"
# Its two import libraries, from the map: TEXT32 for os2sel4 and OS2CHAR2 for
# the reference on ArcaOS (D-268, D-270); each one is read back and compared
# with the map.
for m in TEXT32 OS2CHAR2; do
    python3 "$ROOT/tools/implib/implib.py" crear "$ROOT/api/text32.toml" "$m" "$OUT/$m.LIB"
    python3 "$ROOT/tools/implib/implib.py" comprobar "$ROOT/api/text32.toml" "$m" "$OUT/$m.LIB"
done

# Test guests of the S6b image.
for f in initfail initfdll noexist wnulo wcero; do
    wasm -q -fo="$OUT/$f.o" "$ROOT/test/s6b/$f.asm"
done
cat > "$OUT/initfdll.lnk" <<LNK
system os2v2_dll initinstance terminstance
$DLL_OPTS
option offset=0x1E000000
option start=IfEntrada
name $OUT/INITFAIL.DLL
file $OUT/initfdll.o
export IfFun.1
LNK
wlink @"$OUT/initfdll.lnk"
printf 'system os2v2\noption quiet\nname %s\nfile %s\nimport IfFun INITFAIL.IfFun\nimport DosWrite DOSCALLS.282\nimport DosExit DOSCALLS.234\n' \
    "$OUT/INITFAIL.EXE" "$OUT/initfail.o" > "$OUT/initfail.lnk"
wlink @"$OUT/initfail.lnk"
printf 'system os2v2\noption quiet\nname %s\nfile %s\nimport Ausente AUSENTE.1\n' \
    "$OUT/NOEXIST.EXE" "$OUT/noexist.o" > "$OUT/noexist.lnk"
wlink @"$OUT/noexist.lnk"
for f in WNULO WCERO; do
    printf 'system os2v2\noption quiet\nname %s\nfile %s\nimport DosWrite DOSCALLS.282\nimport DosExit DOSCALLS.234\n' \
        "$OUT/$f.EXE" "$OUT/$(echo $f | tr '[:upper:]' '[:lower:]').o" > "$OUT/$f.lnk"
    wlink @"$OUT/$f.lnk"
done

# Test guests of the S10 image (test/s10/).
wasm -q -fo="$OUT/libera.o" "$ROOT/test/s10/libera.asm"
printf 'system os2v2\noption quiet\nname %s\nfile %s\nimport DosAllocMem DOSCALLS.299\nimport DosFreeMem DOSCALLS.304\nimport DosWrite DOSCALLS.282\nimport DosExit DOSCALLS.234\n' \
    "$OUT/LIBERA.EXE" "$OUT/libera.o" > "$OUT/libera.lnk"
wlink @"$OUT/libera.lnk"

# The acceptance program of hito 5 (Spec H5, R0; D-227): no C runtime, explicit
# imports; the DLL has per-process initialization and termination (D-148).
H5="$ROOT/guest/hito5"
H5WCC="$WCC -wx -we -i=$H5"
$H5WCC -fo="$OUT/hito5.o" "$H5/hito5.c"
$H5WCC -fo="$OUT/hito5dll.o" "$H5/hito5dll.c"
wasm -q -fo="$OUT/h5ini.o" "$H5/h5ini.asm"
cat > "$OUT/hito5dll.lnk" <<LNK
system os2v2_dll initinstance terminstance
$DLL_OPTS
option start=H5Entrada
name $OUT/HITO5.DLL
file $OUT/hito5dll.o
import DosWrite DOSCALLS.282
export H5Registro.1
export H5Consulta.2
LNK
wlink @"$OUT/hito5dll.lnk"
cat > "$OUT/hito5.lnk" <<LNK
system os2v2
option quiet
name $OUT/HITO5.EXE
file $OUT/h5ini.o
file $OUT/hito5.o
@$H5/hito5.lnk
LNK
wlink @"$OUT/hito5.lnk"
# HITO5BM.EXE (Spec H5, R1; D-227): the same program with the C runtime and
# _beginthread, only for its import dump; it is not part of the map of hito 5.
wcc386 -q -bt=os2 -bm -s -ox -wx -we -i="$H5" -dH5_BM -fo="$OUT/hito5bm.o" "$H5/hito5.c"
cat > "$OUT/hito5bm.lnk" <<LNK
system os2v2
option quiet
name $OUT/HITO5BM.EXE
file $OUT/hito5bm.o
@$H5/hito5.lnk
LNK
wlink @"$OUT/hito5bm.lnk"

# The command interpreter of H10 (Spec H10, R1; D-328, D-337): the Open Watcom
# C runtime of toolchain.lock, single-threaded, and its import dump.
H10SH="$ROOT/guest/h10sh"
wcc386 -q -bt=os2 -s -ox -wx -we -fo="$OUT/h10sh.o" "$H10SH/h10sh.c"
cat > "$OUT/H10SH.lnk" <<LNK
system os2v2
option quiet
option map=$OUT/H10SH.map
name $OUT/H10SH.EXE
file $OUT/h10sh.o
@$H10SH/h10sh.lnk
LNK
wlink @"$OUT/H10SH.lnk"
python3 "$ROOT/tools/lxdump/lxdump.py" "$OUT/H10SH.EXE" > "$OUT/H10SH.imports.txt"
wcc386 -q -bt=os2 -s -ox -wx -we -fo="$OUT/h10rt.o" "$H10SH/h10rt.c"
cat > "$OUT/H10RT.lnk" <<LNK
system os2v2
option quiet
name $OUT/H10RT.EXE
file $OUT/h10rt.o
LNK
wlink @"$OUT/H10RT.lnk"

# The acceptance program of hito 6 (Spec H6, R8; D-268, D-270): the same
# objects linked twice, against TEXT32.LIB for os2sel4 and against
# OS2CHAR2.LIB for the reference on ArcaOS, with their import dumps (D-39).
H6="$ROOT/guest/h6"
$WCC -wx -we -i="$H6" -fo="$OUT/h6.o" "$H6/h6.c"
wasm -q -fo="$OUT/h6ini.o" "$H6/h6ini.asm"
for v in H6:TEXT32 H6ARCA:OS2CHAR2; do
    cat > "$OUT/${v%%:*}.lnk" <<LNK
system os2v2
option quiet
name $OUT/${v%%:*}.EXE
file $OUT/h6ini.o
file $OUT/h6.o
library $OUT/${v#*:}.LIB
@$H6/h6.lnk
LNK
    wlink @"$OUT/${v%%:*}.lnk"
    python3 "$ROOT/tools/lxdump/lxdump.py" "$OUT/${v%%:*}.EXE" > "$OUT/${v%%:*}.imports.txt"
done

# The demonstration program of the interactive console (Spec H8, R5), linked
# against TEXT32.LIB like H6.EXE, with its import dump (D-39).
ECO="$ROOT/guest/eco"
$WCC -wx -we -i="$ROOT/guest/h6" -fo="$OUT/eco.o" "$ECO/eco.c"
wasm -q -fo="$OUT/ecoini.o" "$ECO/ecoini.asm"
cat > "$OUT/ECO.lnk" <<LNK
system os2v2
option quiet
name $OUT/ECO.EXE
file $OUT/ecoini.o
file $OUT/eco.o
library $OUT/TEXT32.LIB
@$ECO/eco.lnk
LNK
wlink @"$OUT/ECO.lnk"
python3 "$ROOT/tools/lxdump/lxdump.py" "$OUT/ECO.EXE" > "$OUT/ECO.imports.txt"

# D-148: no shared object and, with an entry routine, per-process
# initialization and termination.
python3 "$ROOT/tools/lxdump/d148.py" "$TOOLS/lxdump" "$OUT"/*.DLL
echo "guest: DOSCALLS.DLL, NLS.DLL, VIOCALLS.DLL, KBDCALLS.DLL, TEXT32.DLL, sus bibliotecas e invitados de prueba en out/guest/"

# S0 probes: ENTRADA and DLLENT are compared cases of the S6b image (E7).
"$ROOT/scripts/s0-build.sh"
