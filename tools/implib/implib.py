#!/usr/bin/env python3
"""Import libraries of a guest module, generated from the map (Spec H6, R7;
D-268).

`crear` builds with wlib of Open Watcom an OMF library with one import record
by ordinal per exported entry of the map file (kind remote, local or
provisional; the private ones are not exported). The module of the records is
the one given: TEXT32 for os2sel4 and OS2CHAR2 for the reference on ArcaOS
(D-268, D-270), with the same names and ordinals. The library is not copied
from os2char2.lib.

`comprobar` reads the library back with dmpobj and compares its import
records, (module, symbol, ordinal), with the map: same set, nothing else.

Usage: implib.py crear MAPA MODULO LIB
       implib.py comprobar MAPA MODULO LIB
Exits with 0 on success; on a difference it prints it and exits with 1.
"""

import re
import subprocess
import sys
import tomllib

EXPORTADAS = ("remote", "local", "provisional")


def entradas(mapa):
    """{(symbol, ordinal)} of the exported entries of the map file."""
    with open(mapa, "rb") as f:
        doc = tomllib.load(f)
    return {(e["name"], e["ordinal"]) for e in doc.get("export", []) if e["kind"] in EXPORTADAS}


def registros(texto):
    """{(module, symbol, ordinal)} of the imports by ordinal in an output of
    dmpobj, and the number of imports by name (none is expected)."""
    lineas = texto.splitlines()
    res, por_nombre = set(), 0
    for i, linea in enumerate(lineas):
        if "DLL Import by" not in linea:
            continue
        if "Ordinal" not in linea:
            por_nombre += 1
            continue
        m = re.match(r"\s*'([^']*)'\.'([^']*)'\s*@(\d+)\s*$", lineas[i + 1] if i + 1 < len(lineas) else "")
        if m is None:
            raise ValueError(f"registro de importación ilegible: {lineas[i + 1:i + 2]}")
        res.add((m.group(2), m.group(1), int(m.group(3))))
    return res, por_nombre


def diferencias(mapa_entradas, modulo, texto):
    """Lines that describe each difference between the library and the map."""
    leidos, por_nombre = registros(texto)
    esperados = {(modulo, s, o) for s, o in mapa_entradas}
    salida = [f"falta {m}.{s} @{o}" for m, s, o in sorted(esperados - leidos)]
    salida += [f"sobra {m}.{s} @{o}" for m, s, o in sorted(leidos - esperados)]
    if por_nombre:
        salida.append(f"{por_nombre} importaciones por nombre")
    return salida


def crear(mapa, modulo, lib):
    ordenes = [f"++{s}.{modulo}..{o}" for s, o in sorted(entradas(mapa), key=lambda e: e[1])]
    subprocess.run(["wlib", "-q", "-n", lib] + ordenes, check=True)


def comprobar(mapa, modulo, lib):
    texto = subprocess.run(["dmpobj", lib], check=True, capture_output=True, text=True,
                           encoding="latin-1").stdout
    errores = diferencias(entradas(mapa), modulo, texto)
    for e in errores:
        print(f"implib: {lib}: {e}")
    return not errores


def main(argv):
    if len(argv) != 5 or argv[1] not in ("crear", "comprobar"):
        print(__doc__, file=sys.stderr)
        return 2
    _, accion, mapa, modulo, lib = argv
    if accion == "crear":
        crear(mapa, modulo, lib)
        return 0
    return 0 if comprobar(mapa, modulo, lib) else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
