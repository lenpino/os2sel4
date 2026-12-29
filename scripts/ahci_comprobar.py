#!/usr/bin/env python3
"""Summary of a run of the AHCI probe of Spec SB (test/ahci/), steps 1 and 2.

Usage: ahci_comprobar.py SERIAL_LOG IMAGEN

Reads the «AHCI » lines of COM2 and checks:
  - the probe ended («AHCI fin») and no line says that it stopped before;
  - step 1: one AHCI controller, a device Untyped that covers BAR5, an
    interrupt pin, and whether MSI is present (information, not a check);
  - step 2: AHCI enabled, one port with a disk, every command with its
    addresses accepted by the check of the pool, 512 bytes transferred, both
    IDENTIFY equal, and no byte changed in the guards nor after the 512;
  - IDENTIFY decoded: the number of sectors must be that of IMAGEN;
  - the close: port stopped and bus master off.
It gives no time: the run without acceleration is functional only (Spec SB,
5). Exits with 0 if no check failed.
"""

import os
import re
import sys

CMD_ST, CMD_FRE, CMD_FR, CMD_CR = 1 << 0, 1 << 4, 1 << 14, 1 << 15
GHC_AE = 1 << 31
COMMAND_MASTER = 1 << 2


def campos(linea):
    return {k: int(v, 0) for k, v in re.findall(r"(\w+)=(0x[0-9a-f]+|\d+)(?= |$)", linea)}


def texto(palabras, desde, hasta):
    """ATA string: two characters per word, the high byte first."""
    b = b"".join(bytes([w >> 8, w & 0xFF]) for w in palabras[desde:hasta])
    return b.decode("latin-1").strip()


def main(ruta, imagen):
    with open(ruta, encoding="latin-1") as f:
        lineas = [l.rstrip("\r\n") for l in f if l.startswith("AHCI ")]
    fallos = 0

    def ok(cond, que):
        nonlocal fallos
        print(("ok     " if cond else "FALLA  ") + que)
        fallos += not cond

    def todas(prefijo):
        return [l for l in lineas if l.startswith("AHCI " + prefijo)]

    def una(prefijo):
        ls = todas(prefijo)
        return campos(ls[0]) if ls else {}

    print("== fin de la sonda")
    ok("AHCI fin" in lineas, "la sonda terminó («AHCI fin»)")
    for l in todas("detenida"):
        if l != "AHCI detenida motivo=fin":
            ok(False, l)

    print("== paso 1: encontrar el controlador")
    ok(una("pci resumen").get("controladores") == 1, "hay un controlador AHCI en el bus PCI")
    ok(una("bar5").get("cubierto") == 1, "un untyped de dispositivo cubre BAR5")
    ok(una("controlador").get("pin", 0) != 0, "el controlador declara un pin de interrupción")
    for l in todas("controlador") + todas("msi") + todas("untyped"):
        print("info   " + l[5:])

    print("== paso 2: preparar el controlador")
    ok(bool(una("global").get("ghc", 0) & GHC_AE), "AHCI quedó habilitado")
    discos = [l for l in todas("puerto detenido") if l.endswith("tipo=disco")]
    ok(len(discos) == 1, "un puerto tiene un disco")
    detenidos = [campos(l) for l in todas("puerto detenido")]
    ok(bool(detenidos) and not any(c["cmd"] & (CMD_ST | CMD_CR | CMD_FRE | CMD_FR) for c in detenidos),
       f"los {len(detenidos)} puertos quedaron detenidos antes de usar el pool")
    dma = [campos(l) for l in todas("comprobacion_dma")]
    ok(len(dma) == 2 and all(c["resultado"] == 0 for c in dma), "la comprobación aceptó las direcciones de los 2 comandos")
    tr = [campos(l) for l in todas("identify bytes_transferidos")]
    ok(len(tr) == 2 and all(c["bytes_transferidos"] == 512 for c in tr), "cada IDENTIFY transfirió 512 bytes")
    ok(len(tr) == 2 and all(c["bytes_distintos_tras_512"] == 0 for c in tr), "nada cambió en el buffer después de los 512 bytes")
    ok(una("identify iguales").get("iguales") == 1, "los dos IDENTIFY son iguales")
    g = [campos(l) for l in todas("guardas")]
    ok(len(g) == 4 and all(c["bytes_distintos"] == 0 for c in g), "las guardas no cambiaron en ninguna de las 4 revisiones")

    print("== IDENTIFY")
    w = []
    for l in todas("identify desde"):
        w += [int(x, 16) for x in l.split("palabras=")[1].split()]
    ok(len(w) == 256, "el registro tiene las 256 palabras")
    if len(w) == 256:
        s28 = w[60] | w[61] << 16
        s48 = w[100] | w[101] << 16 | w[102] << 32 | w[103] << 48
        print(f"info   modelo «{texto(w, 27, 47)}», versión «{texto(w, 23, 27)}», serie «{texto(w, 10, 20)}»")
        print(f"info   LBA={w[49] >> 9 & 1} DMA={w[49] >> 8 & 1} sectores_28={s28} sectores_48={s48}")
        ok(s28 * 512 == os.path.getsize(imagen), "los sectores que declara el disco son los de la imagen")

    print("== cierre")
    c = una("puerto cierre")
    ok("cmd" in c and not c["cmd"] & (CMD_ST | CMD_CR | CMD_FRE | CMD_FR), "el puerto quedó detenido")
    c = una("cierre")
    ok("comando" in c and not c["comando"] & COMMAND_MASTER, "el bus master quedó apagado")
    print(f"ahci: {'ok' if fallos == 0 else 'FALLA'}, {fallos} fallas")
    return fallos != 0


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    sys.exit(main(sys.argv[1], sys.argv[2]))
