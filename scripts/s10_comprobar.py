#!/usr/bin/env python3
"""Checks the serial logs of the S10 image (Spec S10; test/s10/README.md).

Usage: s10_comprobar.py <serial.log (COM2)> <com1.log>

Exits with 0 if the run is complete and correct, 1 if it is not complete yet
(the caller keeps waiting) and 2 on a definitive failure, printing why.

COM2 must hold, in order, the six «S3 servidor <name> listo», for every case
of the startup list its «os2: exec <PROGRAM> pid=<n> hmod=<n>» and its
«os2: fin pid=<n> …» line with the expected end, and «os2: arranque
terminado»; no line may start with «memoria: », «objetos: », «consola: »,
«srvloop: », «S3 FALLO SERVIDOR» nor «S3 arranque detenido». Cases:
  1 LIBERA.EXE   (R1, D-212) the read after DosFreeMem ends the process with
                 an exception in LIBERA; COM1 holds «LIBERA antes» and not
                 «LIBERA despues» (a functional regression: in B it does not
                 tell whether the translation was invalidated)
  2 TLML.EXE     (R6, D-193, D-206) ends with motivo=exit codigo=0;
                 test-s10.sh compares its COM1 lines with the reference
                 TLM-LOCAL (scripts/s0-compare.py)
  3 QUERYMEM.EXE (R6b, D-237) ends with motivo=exit codigo=0; test-s10.sh
                 compares its COM1 lines with the reference QUERYMEM
  4 HILOSB.EXE   (R7, D-208) ends with motivo=exit codigo=0 and its COM1
                 lines are exactly HILOSB_ESPERADO (entry state of a thread,
                 CREATE_SUSPENDED and DosResumeThread, 14 threads and the
                 16th with 164, thread-local memory per thread, and
                 since R8 DosWaitThread with 309, 294 and ptid = 0), with
                 usados.antes and usados.despues of any value
  5 HILOSBN.EXE  (R7, D-208) DosCreateThread with ptid = NULL ends the
                 process with an exception (motivo=excepcion tipo=1) before
                 the thread is created: COM1 holds «nulo_ptid antes=1» and
                 no «nulo_ptid apiret»
  6 REUSO.EXE    (R9, D-208, D-210) ends with motivo=exit codigo=0 and its
                 COM1 lines are exactly REUSO_ESPERADO: the code after
                 DosExit(EXIT_THREAD) never runs, 100 threads reuse the same
                 slot with their initial state, and a pending wait gets its
                 reply once when the slot is reused afterwards
  7 HILOSBW.EXE  (precision of D-209 of 2 November 2026) DosWaitThread with
                 a freed page as ptid ends the process with an exception
                 (motivo=excepcion tipo=1) in DOSCALLS: COM1 holds the
                 creation of the live thread, alloc and free with 0, and no
                 «espera_ptid apiret»
  8-12 TLM.EXE, HILOS.EXE, HILOSU.EXE, HILOSR.EXE and HILOSF.EXE (R10), the
                 dual S0 probes with threads: only their end (exit 0, exit 0,
                 exit 33, exit 33 and an exception); test-s10.sh compares
                 the lines of the first four with their ArcaOS references
"""

import re
import sys
from pathlib import Path

SERVIDORES = ["time", "memory", "objects", "proc", "console", "os2"]
PRESUPUESTOS = "memoria: presupuestos pool="
FALLOS = ("memoria: ", "objetos: ", "consola: ", "srvloop: ", "S3 FALLO SERVIDOR", "S3 arranque detenido")
EXEC = re.compile(r"^os2: exec (\S+) pid=(\d+) hmod=\d+$")
FIN = re.compile(r"^os2: fin pid=(\d+) motivo=(\S+)(.*)$")


def ventana_paginas():
    """Frames of a transfer window (Spec S11; precision of D-221), from the constant generated for the s10 image."""
    cabecera = Path(__file__).resolve().parents[1] / "out" / "gen-s10" / "include" / "gen_cspace.h"
    m = re.search(r"#define GEN_WINDOW_BITS (\d+)", cabecera.read_text())
    return (1 << int(m.group(1))) // 0x1000


def lineas(ruta):
    try:
        with open(ruta, "rb") as f:
            texto = f.read().decode("latin-1")
    except FileNotFoundError:
        return []
    return [l.rstrip("\r") for l in texto.split("\n")]


def caso_libera(fin, com1):
    """Case 1: an exception in the EXE, after «LIBERA antes» on COM1."""
    motivo, resto = fin
    if motivo != "excepcion" or "modulo=LIBERA" not in resto:
        return f"LIBERA: se esperaba motivo=excepcion en LIBERA y llegó motivo={motivo}{resto}"
    if "LIBERA antes" not in com1:
        return "LIBERA: falta «LIBERA antes» en COM1"
    if "LIBERA despues" in com1:
        return "LIBERA: la lectura después de DosFreeMem se completó (D-212)"
    return None


def caso_tlml(fin, com1):
    """Case 2: TLML.EXE ends normally (its lines are compared by test-s10.sh)."""
    motivo, resto = fin
    if motivo != "exit" or resto.strip() != "codigo=0":
        return f"TLML: se esperaba motivo=exit codigo=0 y llegó motivo={motivo}{resto}"
    return None


def caso_querymem(fin, com1):
    """Case 3: QUERYMEM.EXE ends normally (its lines are compared by test-s10.sh)."""
    motivo, resto = fin
    if motivo != "exit" or resto.strip() != "codigo=0":
        return f"QUERYMEM: se esperaba motivo=exit codigo=0 y llegó motivo={motivo}{resto}"
    return None


def hilosb_esperado():
    """Fields of HILOSB.EXE (test/s10/hilosb.c): {(case, field): value}; None, any value."""
    e = {("tlm", "alloc"): "0", ("tlm", "dir"): "0x1BC00030",
         ("entrada", "crear_e_"): "0", ("entrada", "tid_e_"): "2", ("entrada", "listo"): "1"}
    for r in ("eax", "ebx", "ecx", "edx", "esi", "edi", "ebp"):
        e[("entrada", r)] = "0x00000000"
    # The entry state of pfn observed in ArcaOS (HILOS, fuentes.md, 29 October 2026).
    e.update({("entrada", "esp_tope"): "0x00000008", ("entrada", "eflags"): "0x00000202",
              ("entrada", "cs"): "0x005B", ("entrada", "ds"): "0x0053", ("entrada", "es"): "0x0053",
              ("entrada", "ss"): "0x0053", ("entrada", "fs"): "0x150B", ("entrada", "gs"): "0x0000",
              ("entrada", "pila4"): "0x12345678", ("entrada", "fpu_cw"): "0x037F",
              ("entrada", "fpu_sw"): "0x0000", ("entrada", "ultid"): "2", ("entrada", "ultid_es_tid"): "1",
              ("entrada", "ulpri"): "0x00000200", ("entrada", "tam_pila"): "0x00008000"})
    # CREATE_SUSPENDED and DosResumeThread (D-208): 0, then 90 on live threads, 309 without a thread.
    e.update({("suspendido", "crear_s_"): "0", ("suspendido", "tid_s_"): "3",
              ("suspendido", "corrio_antes"): "0", ("suspendido", "reanudar"): "0", ("suspendido", "corrio"): "1",
              ("suspendido", "otra_vez"): "90", ("suspendido", "vivo"): "90", ("suspendido", "propio"): "90",
              ("suspendido", "inexistente"): "309", ("suspendido", "sin_hilo"): "309"})
    for k in range(4, 16):
        e[("hilos", f"crear_{k:02d}")] = "0"
        e[("hilos", f"tid_{k:02d}")] = str(k)
    # Every thread: 3 frames of the per-thread block (term of baseline-S10-C), 2 of its GDT, 4 of its
    # stack (cbStack = 0x4000) and those of its transfer window (Spec S11; precision of D-221, generated
    # by stubgen); the TIB block shares the page of thread 1 (D-165).
    e.update({("usados", "antes"): None, ("usados", "despues"): None, ("usados", "por_hilo"): str(9 + ventana_paginas()),
              ("usados", "resto"): "0", ("hilos", "tids_en_orden"): "1", ("hilos", "listos"): "1",
              ("hilos", "crear_16"): "164", ("hilos", "tid_16"): "0x00000000",
              # cbStack = 0 gives 87 (precision of D-208 of 1 November 2026).
              ("hilos", "crear_pila_0"): "87",
              ("tlm", "hechos"): "1", ("tlm", "en_cero"): "1", ("tlm", "propios"): "1",
              ("tlm", "hilo1"): "0x11111111"})
    # DosWaitThread without blocking (R8, D-209): 309, 294 and ptid = 0; *ptid keeps its value.
    e.update({("espera", "solo_cero"): "309", ("espera", "solo_cero_ptid"): "0",
              ("espera", "solo_cero_nowait"): "309", ("espera", "solo_propio"): "309",
              ("espera", "solo_inexistente"): "309", ("espera", "solo_inexistente_ptid"): "999",
              ("espera", "hilo_cero"): "309", ("espera", "hilo_cero_ptid"): "0",
              ("espera", "hilo_propio"): "309", ("espera", "hilo_uno"): "309",
              ("espera", "vivo_nowait"): "294", ("espera", "vivo_nowait_ptid_igual"): "1",
              ("espera", "cero_nowait"): "294", ("espera", "cero_nowait_ptid"): "0"})
    return e


LINEA_S0 = re.compile(r"^S0 (\w+)\.(\w+) (\w+)=(\S+)$")


def campos(com1, sonda):
    """{(case, field): value} of the COM1 lines of sonda, without the header."""
    r = {}
    for l in com1:
        m = LINEA_S0.match(l)
        if m and m.group(1) == sonda and m.group(2) != "cabecera":
            r[(m.group(2), m.group(3))] = m.group(4)
    return r


def caso_hilosb(fin, com1):
    """Case 4: HILOSB.EXE ends normally and its COM1 lines are the expected ones."""
    motivo, resto = fin
    if motivo != "exit" or resto.strip() != "codigo=0":
        return f"HILOSB: se esperaba motivo=exit codigo=0 y llegó motivo={motivo}{resto}"
    vistos, esperado = campos(com1, "HILOSB"), hilosb_esperado()
    for clave, valor in esperado.items():
        if clave not in vistos:
            return f"HILOSB: falta {clave[0]}.{clave[1]}"
        if valor is not None and vistos[clave] != valor:
            return f"HILOSB: {clave[0]}.{clave[1]}={vistos[clave]}, se esperaba {valor}"
    sobran = sorted(set(vistos) - set(esperado))
    if sobran:
        return f"HILOSB: líneas no esperadas: {sobran}"
    return None


def caso_hilosbn(fin, com1):
    """Case 5: DosCreateThread with ptid = NULL raises the exception (D-208)."""
    motivo, resto = fin
    if motivo != "excepcion" or not resto.startswith(" tipo=1 ") or "modulo=DOSCALLS" not in resto:
        return f"HILOSBN: se esperaba motivo=excepcion tipo=1 en DOSCALLS y llegó motivo={motivo}{resto}"
    vistos = campos(com1, "HILOSBN")
    if vistos != {("nulo_ptid", "antes"): "1"}:
        return f"HILOSBN: se esperaba solo nulo_ptid.antes=1 y llegó {vistos}"
    return None


def caso_hilosbw(fin, com1):
    """Case 7: DosWaitThread with an invalid ptid raises the exception (D-209, 2 November 2026)."""
    motivo, resto = fin
    if motivo != "excepcion" or not resto.startswith(" tipo=1 ") or "modulo=DOSCALLS" not in resto:
        return f"HILOSBW: se esperaba motivo=excepcion tipo=1 en DOSCALLS y llegó motivo={motivo}{resto}"
    esperado = {("espera_ptid", "crear"): "0", ("espera_ptid", "alloc"): "0", ("espera_ptid", "free"): "0"}
    vistos = campos(com1, "HILOSBW")
    if vistos != esperado:
        return f"HILOSBW: se esperaba {esperado} y llegó {vistos}"
    return None


def fin_esperado(programa, motivo_esperado, resto_esperado):
    """A dual S0 probe (cases 8 to 12, R10): only its end; test-s10.sh compares its lines."""
    def revisar(fin, com1):
        motivo, resto = fin
        if motivo != motivo_esperado or not resto.strip().startswith(resto_esperado):
            return f"{programa}: se esperaba motivo={motivo_esperado} {resto_esperado} y llegó motivo={motivo}{resto}"
        return None
    return revisar


REUSO_ESPERADO = {
    ("tlm", "alloc"): "0",
    # A call to the API after DosExit(EXIT_THREAD) never runs; the slot is reused (R9, D-208).
    ("despues_exit", "crear"): "0", ("despues_exit", "espera"): "0", ("despues_exit", "espera_tid"): "1",
    ("despues_exit", "despues"): "0", ("despues_exit", "crear_nuevo"): "0", ("despues_exit", "mismo_tid"): "1",
    ("despues_exit", "espera_nuevo"): "0", ("despues_exit", "corrio"): "1",
    # 100 threads on the same slot: entry state, thread-local memory and frames in use the same every cycle.
    ("ciclos", "crear"): "100", ("ciclos", "mismo_tid"): "1", ("ciclos", "esperas"): "100",
    ("ciclos", "entrada_ok"): "100", ("ciclos", "usados_constante"): "1",
    # A pending wait when the thread ends and its slot is reused afterwards.
    ("espera_reuso", "crear_t"): "0", ("espera_reuso", "crear_w"): "0", ("espera_reuso", "primera"): "1",
    ("espera_reuso", "primera_apiret"): "0", ("espera_reuso", "primera_tid"): "1",
    ("espera_reuso", "crear_t2"): "0", ("espera_reuso", "mismo_tid"): "1",
    ("espera_reuso", "nuevo_nowait"): "294", ("espera_reuso", "segunda"): "1",
    ("espera_reuso", "segunda_apiret"): "0", ("espera_reuso", "segunda_tid"): "1",
    ("espera_reuso", "bandera_vista"): "1", ("espera_reuso", "espera_w"): "0",
}


def caso_reuso(fin, com1):
    """Case 6: REUSO.EXE ends normally and its COM1 lines are exactly REUSO_ESPERADO."""
    motivo, resto = fin
    if motivo != "exit" or resto.strip() != "codigo=0":
        return f"REUSO: se esperaba motivo=exit codigo=0 y llegó motivo={motivo}{resto}"
    vistos = campos(com1, "REUSO")
    if vistos != REUSO_ESPERADO:
        dif = sorted(set(vistos.items()) ^ set(REUSO_ESPERADO.items()))
        return f"REUSO: líneas distintas de las esperadas: {dif}"
    return None


CASOS = [("LIBERA.EXE", caso_libera), ("TLML.EXE", caso_tlml), ("QUERYMEM.EXE", caso_querymem),
         ("HILOSB.EXE", caso_hilosb), ("HILOSBN.EXE", caso_hilosbn), ("REUSO.EXE", caso_reuso),
         ("HILOSBW.EXE", caso_hilosbw), ("TLM.EXE", fin_esperado("TLM", "exit", "codigo=0")),
         ("HILOS.EXE", fin_esperado("HILOS", "exit", "codigo=0")),
         ("HILOSU.EXE", fin_esperado("HILOSU", "exit", "codigo=33")),
         ("HILOSR.EXE", fin_esperado("HILOSR", "exit", "codigo=33")),
         ("HILOSF.EXE", fin_esperado("HILOSF", "excepcion", ""))]


def comprobar(com2, com1):
    """(code, message): 0 complete, 1 incomplete, 2 failure."""
    for l in com2:
        # Spec S10, R4 (D-211): the budgets line of memory is not a failure (memoria_comprobar.py).
        if l.startswith(FALLOS) and not l.startswith(PRESUPUESTOS):
            return 2, f"línea de error en COM2: {l}"
    pos = 0

    def buscar(pred):
        nonlocal pos
        while pos < len(com2):
            m = pred(com2[pos])
            pos += 1
            if m:
                return m
        return None

    for s in SERVIDORES:
        if not buscar(lambda l, s=s: l == f"S3 servidor {s} listo"):
            return 1, f"falta «S3 servidor {s} listo»"
    for n, (programa, revisar) in enumerate(CASOS, 1):
        m = buscar(EXEC.match)
        if not m:
            return 1, f"caso {n}: falta «os2: exec {programa}»"
        if m.group(1) != programa:
            return 2, f"caso {n}: se esperaba {programa} y se lanzó {m.group(1)}"
        pid = m.group(2)
        f = buscar(lambda l, pid=pid: (lambda r: r if r and r.group(1) == pid else None)(FIN.match(l)))
        if not f:
            return 1, f"caso {n}: falta «os2: fin pid={pid}»"
        error = revisar((f.group(2), f.group(3)), com1)
        if error:
            return 2, f"caso {n}: {error}"
    if not buscar(lambda l: l == "os2: arranque terminado"):
        return 1, "falta «os2: arranque terminado»"
    return 0, f"casos 1 a {len(CASOS)} correctos"


def main():
    if len(sys.argv) != 3:
        print(__doc__, file=sys.stderr)
        return 2
    codigo, mensaje = comprobar(lineas(sys.argv[1]), lineas(sys.argv[2]))
    print(mensaje)
    return codigo


if __name__ == "__main__":
    sys.exit(main())
