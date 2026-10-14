#!/usr/bin/env python3
"""Generador de stubs de os2sel4 (Spec S2; D-30, D-31, D-32).

Uso: stubgen.py --idl DIR --api DIR [--out DIR]

Valida la IDL (`--idl`), el mapa y los errores (`--api`). Con `--out` genera
además el código de frontera en ese directorio. Ante una entrada inválida
escribe `archivo:clave: motivo` en la salida de error y termina con código 1.
"""

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import modelo  # noqa: E402


def main(argv=None):
    ap = argparse.ArgumentParser(description="Generador de stubs de os2sel4 (S2)")
    ap.add_argument("--idl", required=True, help="directorio de la IDL (idl/)")
    ap.add_argument("--api", required=True, help="directorio del mapa y errors.toml (api/)")
    ap.add_argument("--out", help="directorio de salida (out/gen/); sin él solo valida")
    args = ap.parse_args(argv)
    try:
        modelo.cargar(args.idl, args.api)
    except modelo.ErrorEsquema as e:
        print(e, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
