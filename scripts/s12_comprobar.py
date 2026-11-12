#!/usr/bin/env python3
"""Checks the serial logs of the S12 image (Spec S12, R2 and R5; test/s12/README.md).

Usage: s12_comprobar.py <serial.log (COM2)> <com1.log>

Exits with 0 if the run is complete and correct, 1 if it is not complete yet
(the caller keeps waiting) and 2 on a definitive failure, printing why.

COM2: the seven «S3 servidor <name> listo», files among them; the three
programs end with code 0; «os2: arranque terminado»; no failure line of a
server; no warning of the debug kernel about a reply to a stopped thread; the
same frames in use after every program (no window retained, D-223).

COM1, S12ARCH (cases of ARCHIVOS with its names; D-253, 3):
- Cases 7 and 1 (same process): the same values as the ArcaOS run of
  docs/investigacion/s0/2026-11-11/ (ARCHIVOS-BASICOS.TXT and the lines
  mismo, cerrar and mismo_cerrado of ARCHIVOS-COMPARTIR.TXT). accion of a
  failed DosOpen is not compared (ArcaOS leaves a meaningless value there and
  os2sel4 does not write it); its handle is 0 with the APIRETs 5, 12 and 110
  (on_error, precision of D-128) and is not compared with the others.
- Cases 2 and 3: the guarantees per chunk of D-255 (4), with the window of
  GEN_WINDOW_BITS: every byte written once, every segment made of whole
  chunks, the shared position at the end of both writes (mismo), and every
  word at the offset of its index (propios_cero). The order of the chunks is
  not fixed; ArcaOS gave one of the allowed orders.
- Case 6 and the large file: derived from files_space (the limit): the fill
  stops exactly at the limit, with 0 bytes and no change (D-255, 1).
- The measurements are present (no threshold: scripts/s12_medidas.py).
S12FIN and S12VER (termination with a write in progress): S12VER opens the
file with sharing denied, finds a size of whole windows of at most half the
limit, and writes the whole limit in one call, but not one more byte.
"""

import re
import sys
import tomllib
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[1]
ARCAOS = RAIZ / "docs" / "investigacion" / "s0" / "2026-11-11"
SERVIDORES = ["time", "memory", "objects", "proc", "console", "files", "os2"]
PROGRAMAS = 3
FALLOS = ("memoria: ", "objetos: ", "consola: ", "files: ", "srvloop: ", "os2: hilo falla",
          "os2: terminacion falla", "S3 FALLO SERVIDOR", "S3 arranque detenido", "S3 FALLA")
AVISOS = ("Attempted to invoke a null cap", "Attempted reply operation when no reply cap")
LINEA = re.compile(r"S0 (\w+)\.(\S+) (\w+)=(.*)")
# «fin errorlevel» is the exit code that the ArcaOS batch recorded; here the
# exit code of each program is checked on COM2.
NO_COMPARADOS = {"cabecera", "trabajo", "sistema", "borrar", "handle_0_borrar", "fin"}
HANDLE_EN_ERROR = {"5", "12", "110"}   # on_error of phf in api/doscalls.toml
FASES = {"mismo_64k": ("mismo", 0x10000), "mismo_mitad": ("mismo", None),
         "propios_cero_64k": ("propios", 0x10000), "propios_cero_mitad": ("propios", None)}
SERIES = {"l64k": 0x10000, "llim": None, "mover": 0, "abrir": 0}
MUESTRAS = 51
MAX_SEG = 64


class Falla(Exception):
    pass


def constantes():
    """(window bytes, space limit) of the s12 image: GEN_WINDOW_BITS that stubgen
    generates and files_space of [limits] (D-245, 8; D-253, 3)."""
    cabecera = (RAIZ / "out" / "gen-s12" / "include" / "gen_cspace.h").read_text()
    bits = int(re.search(r"#define GEN_WINDOW_BITS (\d+)", cabecera).group(1))
    limites = tomllib.loads((RAIZ / "test" / "s12" / "servers.toml").read_text()).get("limits")
    if limites is None:
        limites = tomllib.loads((RAIZ / "idl" / "servers.toml").read_text())["limits"]
    return 1 << bits, int(limites["files_space"])


def entero(v):
    return int(v, 16) if v.startswith("0x") else int(v)


def lineas(ruta):
    try:
        with open(ruta, "rb") as f:
            texto = f.read().decode("latin-1")
    except FileNotFoundError:
        return []
    return [l.rstrip("\r") for l in texto.split("\n") if l.strip()]


def campos(lista, sonda):
    """{case: {field: value}} of the lines of a probe."""
    res = {}
    for l in lista:
        m = LINEA.fullmatch(l)
        if m and m.group(1) == sonda:
            res.setdefault(m.group(2), {})[m.group(3)] = m.group(4)
    return res


def exigir(d, caso, campo, esperado):
    v = d.get(caso, {}).get(campo)
    if v is None:
        raise Falla(f"falta {caso}.{campo}")
    if isinstance(esperado, int):
        if entero(v) != esperado:
            raise Falla(f"{caso}.{campo}={v}, esperado {esperado} (0x{esperado:X})")
    elif v != esperado:
        raise Falla(f"{caso}.{campo}={v}, esperado {esperado}")


def com2(serial):
    for l in serial:
        if any(a in l for a in AVISOS):
            raise Falla(f"aviso del kernel: {l}")
        if l.startswith(FALLOS) and not l.startswith("memoria: presupuestos pool="):
            raise Falla(l)
        if re.match(r"os2: fin pid=\d+ motivo=excepcion", l):
            raise Falla(l)
    for s in SERVIDORES:
        if f"S3 servidor {s} listo" not in serial:
            return 1
    finales = [l for l in serial if re.fullmatch(r"os2: fin pid=\d+ motivo=exit codigo=\d+", l)]
    if len(finales) < PROGRAMAS or "os2: arranque terminado" not in serial:
        return 1
    if any(not l.endswith("codigo=0") for l in finales):
        raise Falla(f"un programa no terminó con código 0: {finales}")
    usados = [m.group(1) for m in (re.match(r"os2: estadisticas vmctl=\d+,(\d+),", l) for l in serial) if m]
    if len(set(usados[1:])) > 1:
        raise Falla(f"frames en uso distintos tras los programas: {usados}")
    return 0


def como_arcaos(nuestro, archivo, casos=None):
    """Every (case, field) of the ArcaOS run, except the ones that are not
    compared, has the same value in os2sel4."""
    ref = campos(lineas(ARCAOS / archivo), "ARCHIVOS")
    if not ref:
        raise Falla(f"falta la referencia {ARCAOS / archivo}")
    n = 0
    for caso, cs in ref.items():
        if caso in NO_COMPARADOS or (casos is not None and caso not in casos):
            continue
        for campo, valor in cs.items():
            # A failed open: pulAction is never written; phf is 0 with the
            # APIRETs of on_error of DosOpen (precision of D-128).
            fallida = cs.get("apiret") not in (None, "0")
            if fallida and (campo == "accion" or (campo == "handle" and cs["apiret"] not in HANDLE_EN_ERROR)):
                continue
            mio = nuestro.get(caso, {}).get(campo)
            if mio != valor:
                raise Falla(f"{caso}.{campo}: os2sel4 {mio}, ArcaOS {valor} ({archivo})")
            n += 1
    return n


def segmentos(d, caso):
    """The printed segments of a phase: [(tag, off, len, idx)]."""
    total = entero(d[caso]["segmentos"])
    if total > MAX_SEG:
        raise Falla(f"{caso}: {total} segmentos, más de los {MAX_SEG} que se imprimen")
    res = []
    for k in range(total):
        s = d.get(f"{caso}_s{k}")
        if s is None:
            raise Falla(f"falta el segmento {k} de {caso}")
        res.append((entero(s["tag"]), entero(s["off"]), entero(s["len"]), entero(s["idx"])))
    return res


def fase(d, caso, tipo, tam, ventana):
    for c in ("crear1", "crear2", "w1_rc_open", "w2_rc_open", "w1_rc", "w2_rc", "vaciar"):
        exigir(d, caso, c, 0)
    exigir(d, caso, "w1_pcb", tam)
    exigir(d, caso, "w2_pcb", tam)
    exigir(d, caso, "ceros_bytes", 0)
    if "otros_bytes" in d[caso] or "resto" in d[caso]:
        raise Falla(f"{caso}: bytes que no son de ningún escritor")
    segs = segmentos(d, caso)
    for tag, off, largo, idx in segs:
        if tag not in (1, 2) or off % ventana or largo % ventana:
            raise Falla(f"{caso}: segmento tag={tag} off=0x{off:X} len=0x{largo:X}, no son trozos enteros de {ventana}")
    if tipo == "mismo":
        # Shared position: each writer's chunks follow each other in its order.
        for c in ("w1_pos", "w2_pos", "tam_final"):
            exigir(d, caso, c, 2 * tam)
        exigir(d, caso, "tag1_bytes", tam)
        exigir(d, caso, "tag2_bytes", tam)
        sig = {1: 0, 2: 0}
        for tag, off, largo, idx in segs:
            if idx != sig[tag]:
                raise Falla(f"{caso}: el escritor {tag} sigue en el índice {idx}, esperado {sig[tag]}")
            sig[tag] = idx + largo // 4
    else:
        # Own positions from 0: every chunk at its own offset; the last one wins.
        for c in ("w1_pos", "w2_pos", "tam_final"):
            exigir(d, caso, c, tam)
        exigir(d, caso, "desalineadas", 0)
        if entero(d[caso]["tag1_bytes"]) + entero(d[caso]["tag2_bytes"]) != tam:
            raise Falla(f"{caso}: tag1_bytes + tag2_bytes distinto de {tam}")


def lleno(d, limite):
    exigir(d, "lleno", "abrir", 0)
    exigir(d, "lleno", "accion", 3)
    tam = 0
    for t in (0x10000, 0x1000, 512, 1):
        caso = f"lleno_{t}"
        n = (limite - tam) // t
        tam += n * t
        exigir(d, caso, "escrituras", n)
        exigir(d, caso, "apiret", 0)
        exigir(d, caso, "pcb", 0)
        for c in ("pos_antes", "pos", "tam"):
            exigir(d, caso, c, tam)
    if "limite" in d["lleno"]:
        raise Falla("lleno: el archivo pasó del doble del límite")
    exigir(d, "lleno", "cerrar", 0)
    exigir(d, "lleno", "vaciar", 0)


def s12arch(d, ventana, limite):
    n = como_arcaos(d, "ARCHIVOS-BASICOS.TXT")
    n += como_arcaos(d, "ARCHIVOS-COMPARTIR.TXT", {"mismo", "cerrar", "mismo_cerrado"})
    exigir(d, "handle_0_vaciar", "apiret", 0)
    if "primera" in d:
        raise Falla(f"una primera apertura de compartir falló: {d['primera']}")
    for caso, (tipo, tam) in FASES.items():
        fase(d, caso, tipo, tam or limite // 2, ventana)
    for c, v in (("abrir", 0), ("escribir", 0), ("pcb", limite), ("distintas", 0), ("cerrar", 0)):
        exigir(d, "grande", c, v)
    for caso, tam in SERIES.items():
        exigir(d, caso, "tam", limite if tam is None else tam)
        exigir(d, caso, "muestras", MUESTRAS)
        for c in ("lote", "mediana_c", "p95_c"):
            if c not in d[caso]:
                raise Falla(f"falta {caso}.{c}")
    lleno(d, limite)
    return n


def s12ver(v, ventana, limite):
    for caso, accion in (("abrir", 1), ("reemplazar", 3), ("vaciar", 3)):
        exigir(v, caso, "apiret", 0)
        exigir(v, caso, "accion", accion)
    tam = entero(v["abrir"]["tam"])
    if tam % ventana or tam > limite // 2:
        raise Falla(f"S12VER: FIN.TMP mide 0x{tam:X}, no un múltiplo de {ventana} hasta {limite // 2}")
    exigir(v, "reemplazar", "tam", 0)
    for caso, pcb in (("llenar", limite), ("uno", 0)):
        exigir(v, caso, "apiret", 0)
        exigir(v, caso, "pcb", pcb)
        exigir(v, caso, "pos", limite)
    exigir(v, "cerrar", "apiret", 0)
    # The size is read after the replacement.
    exigir(v, "vaciar", "tam", 0)
    return tam


def com1_ok(com1):
    a, f, v = campos(com1, "S12ARCH"), campos(com1, "S12FIN"), campos(com1, "S12VER")
    if "fin" not in a:
        return 1, None
    exigir(a, "fin", "fallas", 0)
    if "vaciar" not in v:
        if "fin" in f:
            exigir(f, "fin", "vueltas_no_cero", 1)
        return 1, None
    ventana, limite = constantes()
    n = s12arch(a, ventana, limite)
    exigir(f, "fin", "vueltas_no_cero", 1)
    tam = s12ver(v, ventana, limite)
    return 0, (n, ventana, limite, tam)


def main(argv):
    if len(argv) != 3:
        print("uso: s12_comprobar.py <serial.log> <com1.log>")
        return 2
    serial, com1 = lineas(argv[1]), lineas(argv[2])
    try:
        r = com2(serial)
        if r:
            print("COM2 incompleto")
            return r
        r, datos = com1_ok(com1)
        if r:
            print("COM1 incompleto")
            return r
    except Falla as f:
        print(f"falla: {f}")
        return 2
    n, ventana, limite, tam = datos
    print(f"programas S12 terminados: {n} valores iguales a ArcaOS; casos 2, 3 y 6 con ventana de {ventana} "
          f"bytes y límite de {limite}; S12VER halló FIN.TMP con 0x{tam:X} bytes y el límite libre")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
