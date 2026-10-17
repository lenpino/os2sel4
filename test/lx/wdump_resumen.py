#!/usr/bin/env python3
"""Normalized summary of `wdump -f` to compare with lxdump (Spec S6a, test 1).

Prints, in the lxdump format, the lines that wdump also shows: type, EIP and
ESP (ESP only in an EXE), objects with their slice of the page table and
imported modules. The test compares these lines with the lxdump lines that
start the same way.

Usage: wdump_resumen.py FILE
"""

import re
import subprocess
import sys


def campo(texto: str, etiqueta: str) -> int:
    m = re.search(r"^\s*" + re.escape(etiqueta) + r"\s*=\s*([0-9A-F]+)H", texto, re.MULTILINE)
    if not m:
        raise SystemExit(f"wdump_resumen: falta «{etiqueta}»")
    return int(m.group(1), 16)


def seccion(texto: str, titulo: str) -> list[str]:
    lineas = texto.splitlines()
    for i, linea in enumerate(lineas):
        if linea.strip() == titulo:
            cuerpo = []
            for linea in lineas[i + 2:]:
                if not linea.strip():
                    break
                cuerpo.append(linea.strip())
            return cuerpo
    return []


def main() -> int:
    texto = subprocess.run(["wdump", "-q", "-f", sys.argv[1]], check=True, capture_output=True,
                           text=True).stdout
    flags = campo(texto, "module flags")
    exe = (flags & 0x00038000) == 0  # module type mask (LX §2.2)
    print("tipo " + ("EXE" if exe else "DLL"))
    print(f"eip {campo(texto, 'object # for initial EIP')}:{campo(texto, 'initial EIP'):08X}")
    if exe:
        print(f"esp {campo(texto, 'object # for initial ESP')}:{campo(texto, 'initial ESP'):08X}")
    for m in re.finditer(r"object\s+(\d+): virtual memory size\s*=\s*([0-9A-F]+)H\s*"
                         r"relocation base address\s*=\s*([0-9A-F]+)H\s*"
                         r"object flag bits\s*=\s*([0-9A-F]+)H\s*"
                         r"object page table index\s*=\s*([0-9A-F]+)H\s*"
                         r"# of object page table entries\s*=\s*([0-9A-F]+)H", texto):
        n, tam, base, fl, primera, cuantas = (int(x, 16) if i else int(x) for i, x in enumerate(m.groups()))
        print(f"objeto {n} base={base:08X} tamano={tam:08X} flags={fl:08X} paginas={primera}+{cuantas}")
    for i, nombre in enumerate(seccion(texto, "Import Module Name Table"), 1):
        print(f"importa {i} {nombre}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
