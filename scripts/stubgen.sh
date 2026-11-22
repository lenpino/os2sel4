#!/usr/bin/env bash
# Runs stubgen and links the test DOSCALLS.DLL (Spec S2, R3 and R8); since
# S6b (R5), it also builds the guest with scripts/guest.sh.
# Usage: scripts/stubgen.sh
# Runs in the container; from macOS it re-runs itself there automatically.
#   out/gen/            generated code (idl/ and api/)
#   out/test-dll/       test DOSCALLS.DLL: only the stubs and, since S10 (R6),
#                       the local APIs of guest/doscalls/tlm.c and, since H6b
#                       (R4), flatsel.asm, which its
#                       exports name; not used outside the tests (R3)
#   out/guest/          real DOSCALLS.DLL and NLS.DLL and the S6b test guests

set -euo pipefail
source "$(dirname "$0")/common.sh"
container_exec "$0" "$@"

GEN="$ROOT/out/gen"
DLL_DIR="$ROOT/out/test-dll"

python3 "$ROOT/tools/stubgen/stubgen.py" --idl "$ROOT/idl" --api "$ROOT/api" \
    --servers "$ROOT/idl/servers.toml" --out "$GEN"

rm -rf "$DLL_DIR"
mkdir -p "$DLL_DIR"
wasm -q -fo="$DLL_DIR/doscalls_stubs.o" "$GEN/guest/doscalls_stubs.asm"
wcc386 -q -bt=os2 -zl -s -ox -fo="$DLL_DIR/tlm.o" "$ROOT/guest/doscalls/tlm.c"
wasm -q -fo="$DLL_DIR/flatsel.o" "$ROOT/guest/doscalls/flatsel.asm"
# Own base and internal fixups kept, without flag 10h (Spec S6a, R5; D-70):
# the base is documented in guest/doscalls/README.md.
DOSCALLS_BASE=${DOSCALLS_BASE:-0x1C000000}
cat > "$DLL_DIR/doscalls.lnk" <<LNK
system os2v2_dll
option quiet
option offset=$DOSCALLS_BASE
option internalrelocs
option togglerelocs
name $DLL_DIR/DOSCALLS.DLL
file $DLL_DIR/doscalls_stubs.o
file $DLL_DIR/tlm.o
file $DLL_DIR/flatsel.o
@$GEN/guest/doscalls_exports.lnk
LNK
wlink @"$DLL_DIR/doscalls.lnk"
echo "stubgen: código en out/gen/, DLL de prueba en out/test-dll/DOSCALLS.DLL"

# Guest of the personality and check of D-148 (Spec S6b, R5).
"$ROOT/scripts/guest.sh"
