#!/usr/bin/env python3
"""os2sel4 stub generator (Spec S2; amendment S8; D-30, D-31, D-32, D-130).

Usage: stubgen.py --idl DIR [--idl DIR ...] --api DIR [--servers FILE] [--out DIR]

Validates the servers (`--servers`, by default the `servers.toml` of the first
`--idl`), the IDL (one or several `--idl`, combined; `core/` and `os2/` are
read from each), the map and the errors (`--api`; amendment S3, E6). With
`--out` it also generates the boundary code in that directory. On invalid
input it writes `file:key: reason` to standard error and exits with code 1.
"""

import argparse
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import gen_c  # noqa: E402
import gen_guest  # noqa: E402
import modelo  # noqa: E402


def main(argv=None):
    ap = argparse.ArgumentParser(description="Generador de stubs de os2sel4 (S2)")
    ap.add_argument("--idl", required=True, action="append", help="directorio de la IDL (idl/, con core/ y os2/); se repite")
    ap.add_argument("--api", required=True, help="directorio del mapa y errors.toml (api/)")
    ap.add_argument("--servers", help="servidores (por omisión servers.toml de la primera --idl)")
    ap.add_argument("--out", help="directorio de salida (out/gen/); sin él solo valida")
    args = ap.parse_args(argv)
    try:
        m = modelo.cargar(args.idl, args.api, args.servers)
    except modelo.ErrorEsquema as e:
        print(e, file=sys.stderr)
        return 1
    if args.out:
        escribir(Path(args.out), generar(m))
    return 0


def generar(m):
    """Returns {relative path: text} with all the generated code."""
    salida = {}
    salida.update(gen_c.tipos(m))
    salida.update(gen_c.interfaces(m))
    salida.update(gen_c.despacho(m))
    salida.update(gen_c.servicios(m))
    salida.update(gen_c.constantes(m))
    salida.update(gen_c.cspace(m))
    salida.update(gen_c.tabla_arranque(m))
    salida.update(gen_c.tabla_proc(m))
    salida.update(gen_guest.invitado(m))
    return salida


def escribir(out, archivos):
    """Replaces the contents of `out` with `archivos`, in a fixed order (R8)."""
    if out.exists():
        shutil.rmtree(out)
    for ruta in sorted(archivos):
        destino = out / ruta
        destino.parent.mkdir(parents=True, exist_ok=True)
        with open(destino, "w", encoding="utf-8", newline="\n") as f:
            f.write(archivos[ruta])


if __name__ == "__main__":
    sys.exit(main())
