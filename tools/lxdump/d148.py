#!/usr/bin/env python3
"""Check of D-148 on the guest DLLs (Spec S6b, R5), with the output of lxdump.

Fails if a DLL has an object with flag 0020h (shared) or an entry routine
(EIP OBJECT # other than 0) without the module flags 00000004h and
40000000h (per-process initialization and termination). Values of the LX
specification (docs/fuentes.md, rows of D-148).

Usage: d148.py LXDUMP DLL...  Exits with 0 if every DLL complies.
"""

import re
import subprocess
import sys

OBJ_SHARED = 0x0020
INIT_INSTANCE = 0x00000004
TERM_INSTANCE = 0x40000000


def revisar(lxdump, ruta):
    """List of the violations of D-148 in the DLL ruta."""
    salida = subprocess.run([lxdump, ruta], capture_output=True, text=True).stdout
    errores = []
    if not re.search(r"^tipo DLL$", salida, re.M):
        return [f"no es una DLL ({salida.splitlines()[1] if len(salida.splitlines()) > 1 else 'sin salida'})"]
    banderas = re.search(r"^flags ([0-9A-F]{8})$", salida, re.M)
    eip = re.search(r"^eip (\d+):", salida, re.M)
    if banderas is None or eip is None:
        return ["lxdump no informa los indicadores del módulo o el EIP"]
    flags = int(banderas.group(1), 16)
    for m in re.finditer(r"^objeto (\d+) .* flags=([0-9A-F]{8}) ", salida, re.M):
        if int(m.group(2), 16) & OBJ_SHARED:
            errores.append(f"objeto {m.group(1)} compartido (0020h)")
    if int(eip.group(1)) != 0:
        if not flags & INIT_INSTANCE:
            errores.append("rutina de entrada con inicialización global (sin 00000004h)")
        if not flags & TERM_INSTANCE:
            errores.append("rutina de entrada con terminación global (sin 40000000h)")
    return errores


def main(argv):
    if len(argv) < 3:
        print("uso: d148.py LXDUMP DLL...", file=sys.stderr)
        return 2
    estado = 0
    for ruta in argv[2:]:
        for e in revisar(argv[1], ruta):
            print(f"d148: {ruta}: {e}")
            estado = 1
    if estado == 0:
        print(f"d148: {len(argv) - 2} DLL sin objetos compartidos ni inicialización o terminación globales")
    return estado


if __name__ == "__main__":
    sys.exit(main(sys.argv))
