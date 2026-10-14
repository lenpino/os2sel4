#!/usr/bin/env bash
# Ejecuta stubgen y enlaza el DOSCALLS.DLL de prueba (Spec S2, R3 y R8).
# Uso: scripts/stubgen.sh
# Corre en el contenedor; desde macOS se reejecuta allí automáticamente.
#   out/gen/            código generado (idl/ y api/)
#   out/test-dll/       DOSCALLS.DLL de prueba: solo los stubs; no se usa fuera
#                       de las pruebas (R3)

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
cat > "$DLL_DIR/doscalls.lnk" <<LNK
system os2v2_dll
option quiet
name $DLL_DIR/DOSCALLS.DLL
file $DLL_DIR/doscalls_stubs.o
@$GEN/guest/doscalls_exports.lnk
LNK
wlink @"$DLL_DIR/doscalls.lnk"
echo "stubgen: código en out/gen/, DLL de prueba en out/test-dll/DOSCALLS.DLL"
