#!/usr/bin/env python3
"""Sizes of the EXE objects in the QUERYMEM output of os2sel4 (Spec S10, R6b; D-237).

Usage: querymem_tamanos.py <com1.log> <QUERYMEM.lxdump.txt>

Against ArcaOS these fields are excluded (test/s0/querymem/reglas.txt) until
ArcaOS runs the current binary; here they are compared with the vsize of the
same binary, from its lxdump (scripts/s0-build.sh): for exe_cod (the first
executable object) and exe_dat (the first writable object that is not
executable), t0_cb and t1_off are the vsize, t1_cb the rest of its 64 KB
block and interno_cb the bytes from the page of the symbol, at most 0x1000.
Exits with 0 if every field matches, 1 otherwise (printing which).
"""

import re
import sys

OBJETO = re.compile(r"^objeto (\d+) base=([0-9A-Fa-f]+) tamano=([0-9A-Fa-f]+) flags=([0-9A-Fa-f]+) ")
CAMPO = re.compile(r"^S0 QUERYMEM\.(exe_cod|exe_dat) (\w+)=0x([0-9A-Fa-f]+)$")
BLOQUE = 0x10000
PAGINA = 0x1000


def main():
    if len(sys.argv) != 3:
        print(__doc__, file=sys.stderr)
        return 1
    objetos = []
    for l in open(sys.argv[2], encoding="latin-1").read().split("\n"):
        m = OBJETO.match(l)
        if m:
            objetos.append((int(m.group(3), 16), int(m.group(4), 16)))
    cod = next((v for v, f in objetos if f & 0x4), None)
    dat = next((v for v, f in objetos if f & 0x2 and not f & 0x4), None)
    campos = {}
    for l in open(sys.argv[1], "rb").read().decode("latin-1").replace("\r", "").split("\n"):
        m = CAMPO.match(l)
        if m:
            campos[(m.group(1), m.group(2))] = int(m.group(3), 16)
    malos = []
    for caso, vsize in (("exe_cod", cod), ("exe_dat", dat)):
        if vsize is None or (caso, "off") not in campos:
            malos.append(f"{caso}: falta el objeto en el lxdump o la línea off en COM1")
            continue
        pagina = campos[(caso, "off")] & ~(PAGINA - 1)
        esperado = {"t0_cb": vsize, "t1_off": vsize, "t1_cb": BLOQUE - vsize,
                    "interno_cb": min(vsize - pagina, PAGINA)}
        for campo, valor in esperado.items():
            obtenido = campos.get((caso, campo))
            if obtenido != valor:
                malos.append(f"{caso}.{campo}={obtenido if obtenido is None else hex(obtenido)}, se esperaba {hex(valor)}")
    if malos:
        print("querymem_tamanos: " + "; ".join(malos))
        return 1
    print(f"querymem_tamanos: tamaños del EXE iguales al vsize del binario (código {cod:#x}, datos {dat:#x})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
