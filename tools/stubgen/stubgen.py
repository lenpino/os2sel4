#!/usr/bin/env python3
"""Generador de stubs de os2sel4 (Spec S2; enmienda S8; D-30, D-31, D-32, D-130).

Uso: stubgen.py --idl DIR [--idl DIR ...] --api DIR [--servers ARCHIVO] [--out DIR]

Valida los servidores (`--servers`, por omisión `servers.toml` de la primera `--idl`), la IDL
(una o varias `--idl`, que se combinan; de cada una se leen `core/` y `os2/`),
el mapa y los errores (`--api`; enmienda S3, E6). Con `--out` genera además el
código de frontera en ese directorio. Ante una entrada inválida escribe
`archivo:clave: motivo` en la salida de error y termina con código 1.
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
    """Devuelve {ruta relativa: texto} con todo el código generado."""
    salida = {}
    salida.update(gen_c.tipos(m))
    salida.update(gen_c.interfaces(m))
    salida.update(gen_c.despacho(m))
    salida.update(gen_c.servicios(m))
    salida.update(gen_c.constantes(m))
    salida.update(gen_c.cspace(m))
    salida.update(gen_c.tabla_arranque(m))
    salida.update(gen_guest.invitado(m))
    return salida


def escribir(out, archivos):
    """Reemplaza el contenido de `out` por `archivos`, en orden fijo (R8)."""
    if out.exists():
        shutil.rmtree(out)
    for ruta in sorted(archivos):
        destino = out / ruta
        destino.parent.mkdir(parents=True, exist_ok=True)
        with open(destino, "w", encoding="utf-8", newline="\n") as f:
            f.write(archivos[ruta])


if __name__ == "__main__":
    sys.exit(main())
