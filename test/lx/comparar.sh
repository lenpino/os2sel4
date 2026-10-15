#!/usr/bin/env bash
# Prueba 1 de S6a (R6; D-74): lxdump frente al fixture versionado, frente al
# resumen normalizado de wdump y frente a hello.imports.txt.
# Uso: comparar.sh LXDUMP RAIZ ARCHIVO...  (el primero es hello.exe)
set -euo pipefail
LXDUMP=$1 RAIZ=$2
shift 2
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

HELLO=$1
"$LXDUMP" "$HELLO" > "$T/hello.lxdump.txt"
diff -u "$RAIZ/test/fixtures/hello.lxdump.txt" "$T/hello.lxdump.txt"
echo "comparar: hello.exe coincide con test/fixtures/hello.lxdump.txt"

grep -v '^#' "$RAIZ/test/fixtures/hello.imports.txt" > "$T/imports.wdump"
sed -n 's/^import //p' "$T/hello.lxdump.txt" > "$T/imports.lxdump"
diff -u "$T/imports.wdump" "$T/imports.lxdump"
echo "comparar: importaciones de hello.exe iguales a hello.imports.txt ($(wc -l < "$T/imports.lxdump"))"

for f in "$@"; do
    python3 "$RAIZ/test/lx/wdump_resumen.py" "$f" > "$T/w"
    "$LXDUMP" "$f" | grep -E '^(tipo|eip|esp|objeto|importa) ' > "$T/l"
    diff -u "$T/w" "$T/l"
    echo "comparar: $(basename "$f"): tipo, EIP, ESP, objetos, páginas e importaciones iguales a wdump"
done
