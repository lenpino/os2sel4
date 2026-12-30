#!/usr/bin/env python3
"""Summary of a run of the AHCI probe of Spec SB (test/ahci/), steps 1 to 9.

Usage: ahci_comprobar.py SERIAL_LOG IMAGEN

Reads the «AHCI » lines of COM2, checks the criteria 6 to 9 of the spec that the
probe can show, and prints its measurements. The sectors of IMAGEN are checked
by scripts/ahci_imagen.py. Lines:
  ok, FALLA   a check of the probe;
  info        a value, or a result of the devices that is not a fault of the
              probe: late writes after a stop are a result (Spec SB, 4.5).
Exits with 0 if no check failed.
"""

import os
import re
import sys

CMD_ST, CMD_FRE, CMD_FR, CMD_CR = 1 << 0, 1 << 4, 1 << 14, 1 << 15
GHC_AE = 1 << 31
COMMAND_MASTER = 1 << 2
TFES = 1 << 30
MINIMO_VALIDOS = 20  # Spec SB, 4.5
MODOS = {"sondeo": "sondeo", "irq": "interrupción"}
PASOS = ("arranque", "identify_1", "identify_2", "transferencia", "interrupcion", "procesador",
         "copia", "error", "parada", "cierre")


def campos(linea):
    return {k: int(v, 0) for k, v in re.findall(r"(\w+)=(0x[0-9a-f]+|\d+)(?= |$)", linea)}


def palabra(linea, nombre):
    m = re.search(rf"\b{nombre}=(\S+)", linea)
    return m.group(1) if m else ""


def miles(n):
    return f"{n:,}".replace(",", " ")


def percentil(xs, p):
    """The nearest rank, as scripts/lb.py."""
    xs = sorted(xs)
    return xs[max(0, -(-len(xs) * p // 100) - 1)]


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
    tr = [campos(l) for l in todas("identify is=")]
    ok(len(tr) == 2 and all(c["bytes_transferidos"] == 512 for c in tr), "cada IDENTIFY transfirió 512 bytes")
    ok(len(tr) == 2 and all(c["bytes_distintos_tras_512"] == 0 for c in tr), "nada cambió en el buffer después de los 512 bytes")
    ok(una("identify iguales").get("iguales") == 1, "los dos IDENTIFY son iguales")
    g = [campos(l) for l in todas("guardas")]
    ok([palabra(l, "paso") for l in todas("guardas")] == list(PASOS) and all(c["bytes_distintos"] == 0 for c in g),
       f"las guardas no cambiaron en ninguna de las {len(PASOS)} revisiones")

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
        print(f"info   caché de escritura activa={w[85] >> 5 & 1}")
        ok(s28 * 512 == os.path.getsize(imagen), "los sectores que declara el disco son los de la imagen")

    print("== pasos 3 y 4: transferencias (µs, 64 de cada una)")
    series = [(palabra(l, "modo"), palabra(l, "op"), campos(l), [int(x) for x in palabra(l, "ns").split(",")])
              for l in todas("serie")]
    discos_ = [x for x in series if x[0] in MODOS]
    ok(len(discos_) == 24, "están las 24 series de lectura, escritura y vaciado")
    ok(all(c["fallos"] == 0 and len(ns) == 64 for _, _, c, ns in discos_), "ninguna orden falló")
    ok(all(c["bytes_distintos"] == 0 for _, _, c, _ in discos_), "todos los bytes leídos son los esperados")
    print("info   modo         operación     bytes   mediana       p95    máximo")
    for modo, op, c, ns in discos_:
        print(f"info   {MODOS.get(modo, modo):<12} {op:<10} {c['bytes']:>8} "
              + " ".join(f"{v / 1000:9.1f}" for v in (percentil(ns, 50), percentil(ns, 95), max(ns))))

    print("== atribución de la interrupción (D-326)")
    c = una("irq resumen")
    ok(c.get("con_irq", 0) > 0 and c.get("con_irq") + c.get("sin_fin", 1) == c.get("recibidas") and c.get("badge_otro") == 0,
       f"cada una de las {c.get('con_irq')} órdenes con interrupción recibió su notificación")
    ok(c.get("sin_irq", 0) > 0 and c.get("negativas_con") == 0,
       f"ninguna de las {c.get('sin_irq')} órdenes con la interrupción apagada produjo una notificación")
    ok(c.get("pendientes") == 0, "no había notificaciones pendientes antes de ninguna orden")

    print("== paso 5: procesador libre durante 65 536 bytes seguidos")
    ps = todas("procesador")
    ok(len(ps) == 4 and all(campos(l)["fallos"] == 0 and campos(l)["bytes_distintos"] == 0 for l in ps),
       "las 4 cargas terminaron sin fallos y con los datos correctos")
    for l in ps:
        c = campos(l)
        solos = (c["solo_antes_por_ms"], c["solo_despues_por_ms"])
        ms = c["ns"] / 1e6
        libre = 100 * c["cuenta"] / ms / (sum(solos) / 2)
        ocupado = c["ns"] / 1000 * (1 - libre / 100) / c["ordenes"]
        print(f"info   {MODOS[palabra(l, 'modo')]:<12} {palabra(l, 'op'):<9} libre {libre:5.1f} %  "
              f"órdenes {miles(c['ordenes'])} en {ms:.0f} ms, {c['ns'] / 1000 / c['ordenes']:.1f} µs cada una, "
              f"{ocupado:.1f} µs de procesador cada una; contador solo {miles(solos[0])} y {miles(solos[1])} por ms")

    pt = [x for x in series if x[0].startswith("partes_")]
    ok(len(pt) == 10, "están las partes de 64 lecturas y 64 escrituras con interrupción")
    for modo, op, c, ns in pt:
        print(f"info   {modo[7:]:<9} {op:<10} mediana {percentil(ns, 50) / 1000:7.2f} µs   p95 {percentil(ns, 95) / 1000:7.2f} µs")
    for l in todas("partes"):
        c = campos(l)
        print(f"info   {palabra(l, 'op'):<9} procesador libre durante la espera: "
              f"{100 * c['cuenta'] / (c['espera_ns'] / 1e6) / c['solo_por_ms']:.1f} %")

    print("== paso 6: copia (µs)")
    cs = [x for x in series if x[0] == "copia"]
    ok(len(cs) == 8 and all(c["bytes_distintos"] == 0 for _, _, c, _ in cs), "las 8 copias son exactas")
    for _, op, c, ns in cs:
        print(f"info   {op:<10} {c['bytes']:>8} {percentil(ns, 50) / 1000:9.2f} {percentil(ns, 95) / 1000:9.2f}")

    print("== paso 7: error")
    es = [campos(l) for l in todas("error")]
    ok(len(es) == 2 and all(c["is"] & TFES and c["tfd"] & 1 for c in es), "leer después del final dio un error del disco, en los dos modos")
    ok(len(es) == 2 and all(c["bytes_distintos"] == 0 for c in es), "la lectura fallida no cambió el buffer")
    ok(len(es) == 2 and all(c["lectura_posterior"] == 1 for c in es), "una lectura normal funciona después de recuperar el puerto")
    for l in todas("error"):
        print("info   " + l[5:])

    print("== paso 8: detener y reiniciar con una orden en curso")
    for l in todas("parada lectura"):
        print("info   " + l[5:])
    for proc, que in (("ninguno", "sin detener (control)"), ("puerto", "(a) detener el puerto"),
                      ("controlador", "(b) reiniciar el controlador")):
        xs = [campos(l) for l in todas("parada proc=" + proc + " ")]
        v = [c for c in xs if c["en_curso"] == 1]
        ok(len(xs) == (10 if proc == "ninguno" else 100) and all(c["lectura_posterior"] == 1 for c in xs),
           f"{que}: {len(xs)} intentos, y una lectura normal funciona después de cada uno")
        tarde = sum(c["datos_cambiados"] != 0 for c in v)
        if proc == "ninguno":
            ok(tarde > 0, f"la prueba detecta escrituras: {tarde} de {len(v)} intentos en curso")
            continue
        ok(all(c["guardas_cambiadas"] == 0 for c in xs), f"{que}: las guardas no cambiaron")
        total = una("parada lectura").get("bytes")
        fin = sum(c["prdbc"] == total for c in v)
        control = sum(c["control_cambiado"] != 0 for c in v)
        no_paro = sum(c["paro"] == 0 for c in v)
        veredicto = ("NO MOSTRADO" if len(v) < MINIMO_VALIDOS else
                     "ESCRITURAS TARDÍAS" if tarde or control else "sin escrituras tardías")
        paros = [c["paro_ns"] for c in v] or [0]
        print(f"info   {que}: {veredicto}. Válidos {len(v)}; con datos cambiados {tarde}; con memoria de control "
              f"cambiada {control}; sin terminar el procedimiento {no_paro}; con la lectura ya completa al terminar {fin}; "
              f"duración mediana {percentil(paros, 50) / 1000:.1f} µs, máxima {max(paros) / 1000:.1f} µs")

    print("== paso 9: cierre")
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
