#!/usr/bin/env bash
# Decides which dual S0 probes run on os2sel4 (Spec S0, R4; D-158).
# Usage: scripts/s0-dual.sh [--lista]
# A probe is dual if test/s0/<probe>/reglas.txt exists. It runs on
# os2sel4 if every import of its EXE and of the probe DLLs it needs
# (out/s0/, transitively), read from the LX with lxdump, is an export of the
# api/ map (DOSCALLS and NLS) or of a probe DLL. Prints one line per dual
# probe («<PROBE> corre» or «<PROBE> no corre: <imports>»); with --lista,
# only the LX files that the runnable probes need, one per line.
# Requires scripts/s0-build.sh. Runs in the container; from macOS it re-runs
# itself there automatically.

set -euo pipefail
source "$(dirname "$0")/common.sh"
container_exec "$0" "$@"

MODO=informe
case "${1:-}" in
    "") ;;
    --lista) MODO=lista ;;
    *) die "opción desconocida «$1» (use --lista u omítala)" ;;
esac
[ -d "$ROOT/out/s0" ] || die "falta out/s0/; ejecute scripts/s0-build.sh"
LXDUMP="$ROOT/out/tools/lxdump"
if [ ! -x "$LXDUMP" ]; then
    mkdir -p "$ROOT/out/tools"
    gcc -std=c11 -O2 -Wall -Wextra -Werror -I"$ROOT/lib/lx" -o "$LXDUMP" \
        "$ROOT/tools/lxdump/lxdump.c" "$ROOT/lib/lx/lx.c"
fi

read -r -d '' DECIDIR <<'PY' || true
import re
import subprocess
import sys
import tomllib
from pathlib import Path

modo, raiz, lxdump = sys.argv[1], Path(sys.argv[2]), sys.argv[3]
out = raiz / "out" / "s0"

# Exports of the map: module -> ordinals and names.
mapa = {}
for toml in sorted((raiz / "api").glob("*.toml")):
    datos = tomllib.loads(toml.read_text(encoding="utf-8"))
    if "dll" not in datos:
        continue
    exp = [e for e in datos.get("export", []) if e.get("kind") != "private"]
    mapa[datos["dll"]["name"].upper()] = ({e["ordinal"] for e in exp}, {e["name"] for e in exp})

def imports(lx):
    r = subprocess.run([lxdump, str(lx)], capture_output=True, text=True, check=True)
    return [l.split()[1] for l in r.stdout.splitlines() if l.startswith("import ")]

def probe_dll(modulo):
    for f in out.glob("*"):
        if f.suffix.upper() == ".DLL" and f.stem.upper() == modulo:
            return f
    return None

def revisar(lx, vistos, faltan, archivos):
    if lx in vistos:
        return
    vistos.add(lx)
    archivos.append(lx.name)
    for imp in imports(lx):
        modulo, _, ref = imp.partition(".")
        modulo = modulo.upper()
        if modulo in mapa:
            ordinales, nombres = mapa[modulo]
            if not (ref.isdigit() and int(ref) in ordinales) and ref not in nombres:
                faltan.append(imp)
        elif (dll := probe_dll(modulo)) is not None:
            revisar(dll, vistos, faltan, archivos)
        else:
            faltan.append(imp)

lista = set()
for reglas in sorted((raiz / "test" / "s0").glob("*/reglas.txt")):
    sonda = reglas.parent.name.upper()
    exe = next((f for f in out.glob("*") if f.name.upper() == sonda + ".EXE"), None)
    if exe is None:
        print(f"{sonda} no corre: falta out/s0/{sonda}.EXE")
        continue
    faltan, archivos = [], []
    revisar(exe, set(), faltan, archivos)
    if faltan:
        if modo == "informe":
            print(f"{sonda} no corre: {' '.join(sorted(set(faltan)))}")
    else:
        lista.update(archivos)
        if modo == "informe":
            print(f"{sonda} corre ({' '.join(archivos)})")
if modo == "lista":
    print("\n".join(sorted(lista)))
PY
python3 -c "$DECIDIR" "$MODO" "$ROOT" "$LXDUMP"
