#!/usr/bin/env python3
"""Summary of a run of the ATA probe of Spec H9, R1 (test/h9/).

Usage: h9r1_comprobar.py SERIAL_LOG

Reads the «H9 » lines of COM2 and prints:
  - whether the probe ended («H9 fin») without a «H9 fallo» line;
  - the MADT entries of IRQ 14 and the parameters given to the IOAPIC;
  - the attribution of the interrupt to the pin, with the criterion of the
    review of the R1 instruction: it is attributed only if nothing was
    pending before any command (step 2), every wait received the badge of
    IRQ 14 (step 3), there were commands without interrupt (step 4) and none
    of them left a notification (step 5); with step 3 alone it says only
    that a notification arrived on the handler configured with the MADT;
  - IDENTIFY DEVICE decoded (the words are printed raw by the probe);
  - the reads of the host pattern and the read-back of the writes;
  - the latency per command class, in µs: count, minimum, median and
    maximum (D-324).
Exits with 0 if no check failed.
"""

import re
import statistics
import sys


def campos(linea):
    return dict(re.findall(r"(\w+)=(\S+)", linea))


def texto(palabras, desde, hasta):
    """ATA string: two characters per word, the high byte first."""
    b = bytearray()
    for w in palabras[desde:hasta]:
        b += bytes([w >> 8, w & 0xFF])
    return b.decode("latin-1").strip()


def main(ruta):
    lineas = [l.rstrip("\n") for l in open(ruta, encoding="latin-1") if l.startswith("H9 ")]
    fallos = 0

    def ok(cond, si, no):
        nonlocal fallos
        print(("ok     " if cond else "FALLA  ") + (si if cond else no))
        if not cond:
            fallos += 1

    print("== fin de la sonda")
    malas = [l for l in lineas if l.startswith("H9 fallo") or l.startswith("H9 error")]
    ok("H9 fin" in lineas and not malas, "la sonda terminó («H9 fin») sin líneas de fallo",
       f"la sonda no terminó o tuvo fallos: {malas[:4]}")
    for l in lineas:
        if l.startswith("H9 detenida") and l != "H9 detenida motivo=fin":
            ok(False, "", l)

    print("== IRQ 14 (MADT e IOAPIC)")
    for l in lineas:
        if l.startswith(("H9 madt override", "H9 madt ioapic", "H9 irq14 madt", "H9 irq14 get_ioapic")):
            print("info   " + l[3:])

    print("== atribución de la interrupción al pin")
    r = next((campos(l) for l in lineas if l.startswith("H9 irq resumen")), None)
    if r is None:
        ok(False, "", "falta «H9 irq resumen»")
    else:
        n = {k: int(v) for k, v in r.items()}
        print("info   " + " ".join(f"{k}={v}" for k, v in n.items()))
        paso2 = n["pendientes_antes"] == 0
        paso3 = n["esperadas"] > 0 and n["recibidas"] == n["esperadas"] and n["badge_otro"] == 0
        paso4 = n["sin_irq"] > 0
        paso5 = n["negativas_con_notificacion"] == 0
        if paso2 and paso3 and paso4 and paso5:
            print(f"ok     pasos 2 a 5: las {n['recibidas']} esperas con nIEN = 0 recibieron el badge de la "
                  f"IRQ 14, ninguno de los {n['sin_irq']} comandos con nIEN = 1 dejó una notificación y no "
                  f"hubo nada pendiente antes de un comando: la interrupción se atribuye al pin")
        elif paso3:
            print("info   se recibió una notificación en el manejador configurado con los parámetros de la "
                  "MADT; el pin no quedó verificado (pasos 2, 4 o 5 incumplidos)")
            fallos += 1
        else:
            ok(False, "", "las esperas no recibieron el badge de la IRQ 14")

    print("== IDENTIFY DEVICE")
    pal = []
    for l in lineas:
        if l.startswith("H9 identify irq desde="):
            pal += [int(x, 16) for x in l.split("palabras=")[1].split()]
    if len(pal) != 256:
        ok(False, "", f"IDENTIFY con {len(pal)} palabras")
    else:
        lba28 = pal[60] | pal[61] << 16
        lba48 = pal[100] | pal[101] << 16 | pal[102] << 32 | pal[103] << 48
        print(f"info   modelo «{texto(pal, 27, 47)}» serie «{texto(pal, 10, 20)}» firmware «{texto(pal, 23, 27)}»")
        print(f"info   palabra0={pal[0]:#06x} chs={pal[1]}/{pal[3]}/{pal[6]} (cilindros/cabezas/sectores)")
        print(f"info   capacidades(49)={pal[49]:#06x} lba={(pal[49] >> 9) & 1} dma={(pal[49] >> 8) & 1} "
              f"validez(53)={pal[53]:#06x} multiple(47)={pal[47]:#06x} multiple_actual(59)={pal[59]:#06x}")
        print(f"info   sectores_lba28={lba28} lba48={(pal[83] >> 10) & 1} sectores_lba48={lba48}")
        print(f"info   version_mayor(80)={pal[80]:#06x} comandos(82..87)="
              + " ".join(f"{pal[i]:#06x}" for i in range(82, 88))
              + f" flush_cache={(pal[83] >> 12) & 1} cache_escritura_activa={(pal[85] >> 5) & 1}"
              f" tamano_sector(106)={pal[106]:#06x}")
    ig = next((campos(l) for l in lineas if l.startswith("H9 identify iguales")), {})
    ok(ig.get("iguales") == "1", "IDENTIFY con y sin interrupción dieron las mismas 256 palabras",
       f"IDENTIFY distinto con y sin interrupción: {ig}")

    print("== sectores")
    la = next((campos(l) for l in lineas if l.startswith("H9 lectura anfitrion")), {})
    ok(la.get("distintos") == "0", f"{la.get('sectores')} lecturas del patrón del anfitrión (LBA 1024 a 1087, "
       "con y sin interrupción) iguales al esperado", f"lecturas distintas: {la}")
    es = next((campos(l) for l in lineas if l.startswith("H9 escritura sectores")), {})
    ok(es.get("relectura_distintos") == "0", f"{es.get('sectores')} sectores escritos (LBA 2048 a 2111, fuente "
       f"{es.get('fuente')}) releídos iguales", f"relectura distinta: {es}")
    for l in lineas:
        if l.startswith("H9 lectura lba=0"):
            print("info   sector 0: " + l[len("H9 lectura "):])

    print("== latencia por comando (µs; D-324)")
    print("info   clase: cantidad; total mínimo, mediana y máximo; medianas de espera del dispositivo, "
          "de transferencia por el puerto de datos y de espera de fin")
    clases = {}
    for l in lineas:
        m = re.match(r"H9 med (.+?) lba=\d+ ciclos=\d+ ns=(\d+) espera_ns=(\d+) datos_ns=(\d+) fin_ns=(\d+)$", l)
        if m:
            clases.setdefault(m.group(1), []).append([int(x) / 1000 for x in m.groups()[1:]])
    for clase, v in clases.items():
        tot = [x[0] for x in v]
        med = [statistics.median(x[k] for x in v) for k in (1, 2, 3)]
        print(f"info   {clase:22} n={len(v):3} total min={min(tot):8.1f} med={statistics.median(tot):8.1f} "
              f"max={max(tot):8.1f}; espera={med[0]:8.1f} datos={med[1]:8.1f} fin={med[2]:8.1f}")
    return 1 if fallos else 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print(__doc__, file=sys.stderr)
        sys.exit(2)
    sys.exit(main(sys.argv[1]))
