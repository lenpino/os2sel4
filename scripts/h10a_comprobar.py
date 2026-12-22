#!/usr/bin/env python3
"""Checks of the manifest of the image h10a (Spec H10, H10a; D-343, 8;
test/h10a/README.md).

Usage: scripts/h10a_comprobar.py manifiesto.txt serial.log

The manifest holds the «S0 H10A.<case> <field>=<value>» lines of COM1 that
H10A.EXE and its children write; a child writes under its own case («uno»,
«dos») every time it runs, so a field may repeat: a tuple is the exact
sequence, a single value must be the value of every line. Every expected value comes from the spec,
not from a run:
  uno, dos, wtouch, escritor_despues and the last «repetido»: DosExecPgm
  gives 0 and the child ends normally (TC_EXIT) with its result (1 for
  WTOUCH without arguments, as in H7 R5); module names carry the drive of
  their volume (D-343, 7), and H10ADLL.DLL, which only E: has, answers
  its value through LIBPATH; s0_texto writes «\\» as «\\x5C»;
  escritor: 32 while H10A has the EXE open for writing (D-343, 5), with
  the full path of the EXE in pObjname, as ArcaOS (I-10);
  malo: 191 with the full path (a text of 2 bytes or more that starts with
  neither MZ, LX nor NE: D-203, precision of 21 December 2026); sin_dll: 2 with the module name
  (D-203); falla: a nonzero APIRET (the value of a device failure is not
  documented: the report records it);
  retenido_rc=0 after every case: no hold of a child remains (D-343, 5);
  repetido: every one of the failed creations failed.
COM2 must have the injected read failure of FALLA.EXE. Prints one line per
check («ok» or «FALLA») and exits with 0 if every check passed.
"""

import re
import sys

LINEA = re.compile(r"^S0 H10A\.(\S+) (\S+)=(.*)$")
REPETICIONES = 20

ESPERADOS = [
    ("uno", "exec_rc", "0"), ("uno", "code_terminate", "0x00000000"), ("uno", "code_result", "0x00000000"),
    ("uno", "dll", "0x010A0D11"), ("uno", "modulo_rc", "0"), ("uno", "modulo", '"E:\\x5CH10AUNO.EXE"'),
    ("dos", "exec_rc", "0"), ("dos", "code_terminate", "0x00000000"), ("dos", "code_result", "0x00000000"),
    ("dos", "modulo", '"E:\\x5CH10ADOS.EXE"'), ("dos", "args", ('"segundo programa"', '"tras cerrar"')),
    ("wtouch", "exec_rc", "0"), ("wtouch", "code_terminate", "0x00000000"), ("wtouch", "code_result", "0x00000001"),
    ("escritor", "open_rc", "0"), ("escritor", "exec_rc", "32"), ("escritor", "objeto", '"E:\\x5CH10ADOS.EXE"'),
    ("escritor", "close_rc", "0"),
    ("escritor_despues", "exec_rc", "0"), ("escritor_despues", "code_result", "0x00000000"),
    ("malo", "exec_rc", "191"), ("malo", "objeto", '"E:\\x5CMALO.EXE"'),
    ("sin_dll", "exec_rc", "2"), ("sin_dll", "objeto", '"H10AAUS"'),
    ("repetido", "fallos", str(3 * REPETICIONES)), ("repetido", "exec_rc", "0"),
    ("repetido", "code_result", "0x00000000"), ("fin", "ok", "1"),
]


def main(argv):
    if len(argv) != 3:
        print(__doc__, file=sys.stderr)
        return 2
    valores = {}
    for linea in open(argv[1], encoding="latin-1"):
        m = LINEA.match(linea.rstrip("\r\n"))
        if m:
            valores.setdefault((m.group(1), m.group(2)), []).append(m.group(3))
    fallas = 0

    def informar(ok, texto):
        nonlocal fallas
        print(("ok     " if ok else "FALLA  ") + texto)
        fallas += not ok

    for caso, campo, esperado in ESPERADOS:
        obtenidos = valores.get((caso, campo), [])
        if isinstance(esperado, tuple):
            ok, esperado = obtenidos == list(esperado), ",".join(esperado)
        else:
            ok = obtenidos != [] and all(v == esperado for v in obtenidos)
        informar(ok, f"{caso} {campo}: {','.join(obtenidos) or 'sin línea'} (se espera {esperado})")
    falla = valores.get(("falla", "exec_rc"), [])
    informar(len(falla) == 1 and falla[0] != "0", f"falla exec_rc: {','.join(falla) or 'sin línea'} (se espera distinto de 0)")
    retenidos = [(c, v) for (c, f), vs in valores.items() if f == "retenido_rc" for v in vs]
    informar(len(retenidos) == 10 and all(v == "0" for _, v in retenidos),
             f"retenido_rc: {len(retenidos)} líneas, distintas de 0: {[c for c, v in retenidos if v != '0']}"
             " (se esperan 10, todas 0)")
    serial = open(argv[2], encoding="latin-1").read()
    n = serial.count("files: disco falla de lectura inyectada")
    informar(n == 1 + REPETICIONES, f"fallas de lectura inyectadas en COM2: {n} (se esperan {1 + REPETICIONES})")
    return 1 if fallas else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
