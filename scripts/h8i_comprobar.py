#!/usr/bin/env python3
"""Checker and summary of a run of the interactive image h8i in B (Spec H8,
R5; D-315).

Usage: h8i_comprobar.py [--automatica] RUN_DIR

With --automatica (the run without the manual phase, scripts/test-h8i.sh B
without --manual) the step of the mouse is not looked for; every other check
is the same.

RUN_DIR is a folder of scripts/test-h8i.sh: serial.log (COM2), com1.log and
resultados-vnc.txt. Prints one line per check («ok», «FALLA» or «info»):

  - every key sent by VNC matched (resultados-vnc.txt);
  - ECO.EXE ended with code 0 (Esc), and COM1 is empty (the image has no
    COM1, D-311);
  - no line of COM2 starts with «consola: », «objetos: », «srvloop: », «S3
    FALLO» nor «memoria: » other than the budgets line;
  - the keys of the manual phase, one per line, with the counters of the PS/2
    backend after each one: the step of the mouse is the pair of keys «x» and
    «m» of the checklist, with no key between them; the bytes of the
    auxiliary device dropped between them are information (decision 1 of the
    review of R5: without commands the mouse sends nothing);
  - the interrupts without data, and the cost of VGA: the drawing of the
    whole screen of ECO.EXE (2000 cells) and of the echo of one key.

Exits with 0 if every «ok» check passed, 1 otherwise.
"""

import re
import sys
from pathlib import Path

fallas = 0


def ok(cond, texto):
    global fallas
    print(("ok     " if cond else "FALLA  ") + texto)
    fallas += not cond
    return cond


def info(texto):
    print("info   " + texto)


def campos(linea):
    return {k: int(v, 16) if v.startswith("0x") else int(v) for k, v in re.findall(r"(\w+)=(0x[0-9a-f]+|\d+)", linea)}


def main():
    args = sys.argv[1:]
    automatica = args[:1] == ["--automatica"]
    if automatica:
        args = args[1:]
    if len(args) != 1:
        print(__doc__, file=sys.stderr)
        return 2
    d = Path(args[0])
    log = (d / "serial.log").read_bytes().decode("latin-1").replace("\r", "").splitlines()
    vnc = (d / "resultados-vnc.txt").read_text().splitlines() if (d / "resultados-vnc.txt").exists() else []

    print("== teclas por VNC (D-315)")
    bien = [l for l in vnc if re.search(r" ok( |$)", l)]
    ok(vnc != [] and len(bien) == len(vnc), f"{len(bien)} de {len(vnc)} teclas iguales a lo esperado (resultados-vnc.txt)")
    n_auto = sum(1 for l in vnc if "ucUniChar=" in l)

    print("== fin de ECO.EXE y canales")
    fin = [l for l in log if re.match(r"^os2: fin pid=\d+ motivo=exit codigo=", l)]
    ok(len(fin) == 1 and fin[0].endswith("codigo=0"), f"ECO.EXE terminó con Esc: {fin}")
    com1 = (d / "com1.log").read_bytes() if (d / "com1.log").exists() else b"?"
    ok(com1 == b"", f"COM1 vacío ({len(com1)} bytes): la imagen no tiene COM1")
    mal = [l for l in log if re.match(r"^(consola: |objetos: |srvloop: |S3 FALLO)", l)
           or (l.startswith("memoria: ") and not l.startswith("memoria: presupuestos pool="))]
    ok(not mal, f"sin líneas de fallo en COM2 {mal[:3]}")

    # Keys and counters: each «consola tecla» line is followed by «consola ps2» and «consola med vga».
    eventos = []
    for i, l in enumerate(log):
        if l.startswith("consola tecla "):
            k = campos(l)
            ps2 = next((campos(x) for x in log[i + 1:i + 4] if x.startswith("consola ps2 ")), {})
            med = next((campos(x) for x in log[i + 1:i + 4] if x.startswith("consola med vga ")), {})
            eventos.append((k, ps2, med))
    print(f"== teclas entregadas a ECO.EXE: {len(eventos)} (VNC: {n_auto}, manuales y Esc: {len(eventos) - n_auto})")
    for j, (k, ps2, _) in enumerate(eventos[n_auto:], n_auto):
        c = k.get("caracter", 0)
        vis = chr(c) if 0x20 <= c <= 0x7E else f"0x{c:02x}"
        info(f"tecla {j}: {vis} scan=0x{k.get('scan', 0):02x} estado=0x{k.get('estado', 0):04x} ext={k.get('ext')} "
             f"aux={ps2.get('aux')} vacias={ps2.get('vacias')} descartadas={ps2.get('descartadas')}")

    print("== ratón en la ventana (puerto auxiliar)")
    par = None
    if automatica:
        info("corrida automática: sin fase manual, no se busca el par «x», «m»")
    for j in range(max(n_auto, 1), len(eventos)):
        if eventos[j - 1][0].get("caracter") == ord("x") and eventos[j][0].get("caracter") == ord("m"):
            par = j
    if not automatica and ok(par is not None, "el par «x», «m» de la lista de comprobación está en COM2"):
        antes, despues = eventos[par - 1][1].get("aux", 0), eventos[par][1].get("aux", 0)
        # Decision 1 of the review of R5: without commands the mouse sends
        # nothing; the condition is closed with what is observed, so the
        # count is information, not a check.
        info(f"bytes auxiliares descartados entre «x» y «m»: {despues - antes} (de {antes} a {despues})")
        info("ninguna tecla entre «x» y «m»: son entregas consecutivas de key_read")

    print("== contadores finales del backend PS/2")
    ultimo = next((campos(l) for l in reversed(log) if l.startswith("consola ps2 ")), {})
    info(f"bytes={ultimo.get('bytes')} aux={ultimo.get('aux')} descartadas={ultimo.get('descartadas')} "
         f"vacias={ultimo.get('vacias')} fallas={ultimo.get('fallas')} perdidas={ultimo.get('perdidas')}")
    cw = next((l for l in reversed(log) if l.startswith("consola vga console_write ")), None)
    info(f"console.write con VGA: {cw}")

    print("== costo de VGA en B")
    meds = [m for _, _, m in eventos if m]
    pantalla = [m for m in meds if m.get("celdas_max") == 2000]
    if pantalla:
        m = pantalla[0]
        info(f"pantalla completa (VioScrollUp de ECO.EXE): vga_ns_max={m['vga_ns_max']} celdas=2000 "
             f"ns_por_celda={m['vga_ns_max'] // 2000} textses_ns_max={m['textses_ns_max']}")
    una = [m for m in meds if m.get("celdas_max") == 1 and m.get("peticiones") == 1]
    if una:
        v = sorted(m["vga_ns_max"] for m in una)
        info(f"eco de una tecla (1 celda y el cursor): {len(v)} peticiones, mediana vga_ns={v[len(v) // 2]} "
             f"mínimo={v[0]} máximo={v[-1]}")
    return 1 if fallas else 0


if __name__ == "__main__":
    sys.exit(main())
