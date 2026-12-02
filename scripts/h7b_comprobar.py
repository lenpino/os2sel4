#!/usr/bin/env python3
"""Checks the own tests of the image h7b (Spec H7b, R1; test/h7b/README.md).

Usage: h7b_comprobar.py <com1.log> <serial.log (COM2)>

The dual comparison of the variants of EXCEPCIONES is done by
scripts/s0-compare.py (scripts/test-h7b.sh). This script checks:
  - the RESULTCODES that XCLANZA writes for every child («S0 XCLANZA.<V>
    exec= terminate= result=»);
  - the lines of every run of XCPRUEBA (one «cabecera» each, chosen by its
    «ctx variante»);
  - the lines of COM2 of the rejections of monitor.context and the ends of
    os2proc.xcpt_end.
Every expectation comes from the named constants below (bsexcpt.h, bsedos.h
and bseerr.h of the Toolkit 4.5, docs/fuentes.md; the IDL), never from a
number written by hand. Exits with 0 if everything matches, 1 otherwise,
printing each difference.
"""

import re
import sys

# bsedos.h (docs/fuentes.md, «Procesos, handles, pipes y excepciones»).
TC_EXIT = 0
TC_EXCEPTION = 4
# bsexcpt.h.
XCPT_PROCESS_TERMINATE = 0xC0010001
XCPT_UNWIND = 0xC0000026
EH_UNWINDING = 0x02
EH_EXIT_UNWIND = 0x04
EH_NONCONTINUABLE = 0x01
EH_NESTED_CALL = 0x10
# bseerr.h.
ERROR_INVALID_FUNCTION = 1
ERROR_INVALID_PARAMETER = 87
# Causes of os2proc.xcpt_end (idl/os2/os2proc.toml).
CAUSA_SIN_RESOLVER = 1
CAUSA_REGISTRO = 2
CAUSA_CONTEXTO = 4
# EFLAGS (Intel SDM, vol. 1, 3.4.3) and the bits that XCPRUEBA NORMALIZA sets.
EFL_CF, EFL_ZF, EFL_TF, EFL_DF = 0x1, 0x40, 0x100, 0x400
EFL_IOPL, EFL_NT, EFL_VM = 0x3000, 0x4000, 0x20000
EFL_RESERVADOS = 0xFFC08028   # bits 3, 5, 15 and 22 to 31
# Masks of the helpers of test/h7b/xcpasm.asm: every bit set means equal.
MASCARA_REGISTROS = 0x7F      # ESP, EBX, ESI, EDI, EBP, DF and EAX = 0
MASCARA_VMCALL = 0xF          # EBX, ESI, EDI and EBP
# The exception numbers that the probes raise (test/s0/excepciones/excepciones.c
# and test/h7b/xcprueba.c).
XCPT_USUARIO = 0xE0001234


def resultado(numero):
    """codeResult of TC_EXCEPTION: the 16 low bits of the number (D-303, 1; INF)."""
    return numero & 0xFFFF


EXCEPCION = lambda n: (TC_EXCEPTION, resultado(n))
SALIDA = (TC_EXIT, 0)

# RESULTCODES of every child of XCLANZA.
RESULTCODES = {
    "CADENA": SALIDA, "QUITAR_MEDIO": SALIDA, "DESENROLLAR": SALIDA,
    "UNWIND0": SALIDA,                               # INF: errorlevel 0 in ArcaOS
    "NOCONT": EXCEPCION(XCPT_USUARIO),               # D-303 (1, 3)
    "DESORDEN": SALIDA,                              # OBS HIJO_DESORDEN; D-305 (1)
    "DIRECTO_USR": EXCEPCION(XCPT_USUARIO),          # OBS SINMAN_USR
    "REGISTROS": SALIDA, "NORMALIZA": SALIDA,
    "RECHAZO_CS0": SALIDA, "RECHAZO_SS": SALIDA, "RECHAZO_SEL": SALIDA, "RECHAZO_ILEGIBLE": SALIDA,
    "RECHAZO_FIN": EXCEPCION(0xE0001236),            # PROV (D-299)
    "FS0_CORRUPTO": EXCEPCION(0xE0001237),           # PROV (D-305, 2)
    "REG_FUERA": EXCEPCION(0xE0001238),              # PROV (D-305, 2)
    "REENTRADA2": EXCEPCION(0xE0001241),             # D-303 (3, 4)
    "REENTRADA_HILO": EXCEPCION(0xE0001242),         # PROV
    "SIN_BUCLE": EXCEPCION(0xE0001243),
    "ANIDADA_SW": SALIDA, "UNWIND_AUSENTE": SALIDA,
    "RECHAZO_LDT_CS": SALIDA, "RECHAZO_LDT_SS": SALIDA, "RECHAZO_LDT_DS": SALIDA,   # PROV (1 December 2026)
    "HILOS_FS": SALIDA,
    # Conditions 1 and 2 of 2 December 2026: the first codes always.
    "REENT_AV_DES": EXCEPCION(0xE0001250), "REENT_DESENR": EXCEPCION(0xE0001251),
    "UNWIND0_EN_AVISO": EXCEPCION(0xE0001252),
}

# Ends of os2proc.xcpt_end in COM2: (cause, number), with how many of each.
FINES_XCPT = {
    (CAUSA_SIN_RESOLVER, XCPT_USUARIO): 3,           # NOCONT, DIRECTO_USR, NOCONT_HIJO
    (CAUSA_CONTEXTO, 0xE0001236): 1,
    (CAUSA_REGISTRO, 0xE0001237): 1,
    (CAUSA_REGISTRO, 0xE0001238): 1,
    (CAUSA_SIN_RESOLVER, 0xE0001241): 1,
    (CAUSA_SIN_RESOLVER, 0xE0001242): 1,
    (CAUSA_SIN_RESOLVER, 0xE0001243): 1,
    (CAUSA_SIN_RESOLVER, 0xE0001250): 1,
    (CAUSA_SIN_RESOLVER, 0xE0001251): 1,
    (CAUSA_SIN_RESOLVER, 0xE0001252): 1,
}
# Rejections of monitor.context in COM2 (monitor/monitor.c).
RECHAZOS = {"motivo=selector seg=cs": 3, "motivo=selector seg=ss": 2, "motivo=selector seg=ds": 2,
            "motivo=ilegible": 1}

LINEA = re.compile(r"^S0 ([A-Z0-9_]+)\.(\S+) (\w+)=(.*)$")


def entero(v):
    return int(v, 16) if v.startswith("0x") else int(v)


def leer_com1(ruta):
    """(RESULTCODES of XCLANZA, {variant of XCPRUEBA: {case.field: [values]}})."""
    resultados, corridas, actual = {}, {}, None
    for crudo in open(ruta, encoding="latin-1"):
        m = LINEA.match(crudo.rstrip("\r\n"))
        if not m:
            continue
        sonda, caso, campo, valor = m.groups()
        if sonda == "XCLANZA" and campo in ("exec", "terminate", "result"):
            resultados.setdefault(caso, {})[campo] = entero(valor)
        if sonda != "XCPRUEBA":
            continue
        if caso == "cabecera":
            actual = {}
            continue
        if caso == "ctx" and campo == "variante":
            corridas[valor.strip('"').strip()] = actual
            continue
        if actual is not None:
            actual.setdefault(f"{caso}.{campo}", []).append(valor)
    return resultados, corridas


def llamadas(lineas, caso):
    """The calls «<case>_l<n>» of a run, in order: [(handler, num, flags, nested)]."""
    n, res = 0, []
    while f"{caso}_l{n}.num" in lineas:
        k = f"{caso}_l{n}"
        res.append((entero(lineas[f"{k}.manejador"][0]), entero(lineas[f"{k}.num"][0]),
                    entero(lineas[f"{k}.flags"][0]), entero(lineas[f"{k}.anidado"][0])))
        n += 1
    return res


def main(argv):
    if len(argv) != 3:
        print(__doc__)
        return 2
    resultados, corridas = leer_com1(argv[1])
    com2 = open(argv[2], encoding="latin-1").read()
    fallas = []

    def igual(que, obtenido, esperado):
        if obtenido != esperado:
            fallas.append(f"{que}: {obtenido!r}, se esperaba {esperado!r}")

    for v, (terminate, result) in RESULTCODES.items():
        r = resultados.get(v)
        if r is None:
            fallas.append(f"XCLANZA.{v}: no está")
            continue
        igual(f"XCLANZA.{v}", (r.get("exec"), r.get("terminate"), r.get("result")), (0, terminate, result))

    def corrida(v):
        c = corridas.get(v)
        if c is None:
            fallas.append(f"XCPRUEBA {v}: no corrió")
            return {}
        return c

    def valor(c, clave):
        return entero(c[clave][0]) if clave in c else None

    c = corrida("REGISTROS")
    igual("registros.mascara", valor(c, "registros.mascara"), MASCARA_REGISTROS)
    c = corrida("NORMALIZA")
    f = valor(c, "normaliza.eflags")
    if f is None:
        fallas.append("normaliza.eflags: no está")
    else:
        igual("normaliza: DF, CF y ZF del contexto", f & (EFL_DF | EFL_CF | EFL_ZF), EFL_DF | EFL_CF | EFL_ZF)
        igual("normaliza: IOPL, VM, TF, NT y reservados del vCPU", f & (EFL_IOPL | EFL_VM | EFL_TF | EFL_NT |
                                                                       EFL_RESERVADOS), 0)
    for v in ("RECHAZO_CS0", "RECHAZO_SS", "RECHAZO_SEL", "RECHAZO_ILEGIBLE",
              "RECHAZO_LDT_CS", "RECHAZO_LDT_SS", "RECHAZO_LDT_DS"):
        c = corrida(v)
        igual(f"{v}: APIRET", valor(c, "rechazo.apiret"), ERROR_INVALID_PARAMETER)
        igual(f"{v}: registros sin cambio", valor(c, "rechazo.mascara"), MASCARA_VMCALL)
        igual(f"{v}: sigue", valor(c, "rechazo.fin"), 1)
    # The ends without return: no «raise» nor «fin» line.
    for v, caso, esperadas in (("RECHAZO_FIN", "rechazo_fin", [(1, 0xE0001236, 0, 0)]),
                               ("FS0_CORRUPTO", "fs0", []), ("REG_FUERA", "fuera", [])):
        c = corrida(v)
        igual(f"{v}: llamadas", llamadas(c, caso), esperadas)
        igual(f"{v}: no vuelve", (f"{caso}.raise" in c, f"{caso}.fin" in c), (False, False))
    pt1 = EH_NONCONTINUABLE
    pt2 = EH_NONCONTINUABLE | EH_NESTED_CALL
    for v, caso, numero in (("REENTRADA2", "reentrada2", 0xE0001241), ("REENTRADA_HILO", "reentrada_hilo", 0xE0001242)):
        c = corrida(v)
        igual(f"{v}: llamadas", llamadas(c, caso),
              [(1, numero, 0, 0), (1, XCPT_PROCESS_TERMINATE, pt1, 0), (1, XCPT_PROCESS_TERMINATE, pt2, 1)])
        igual(f"{v}: no vuelve", f"{caso}.raise" in c, False)
    # Condition 1: one control, at most two notices and two unwinds; condition 2: DosUnwindException(0).
    des1 = EH_UNWINDING | EH_EXIT_UNWIND | EH_NESTED_CALL
    des2 = EH_UNWINDING | EH_EXIT_UNWIND
    for v, caso, esperadas in (
            ("REENT_AV_DES", "reent_aviso_des",
             [(1, 0xE0001250, 0, 0), (1, XCPT_PROCESS_TERMINATE, pt1, 0), (1, XCPT_PROCESS_TERMINATE, pt2, 1),
              (1, XCPT_UNWIND, des2, 1)]),
            ("REENT_DESENR", "reent_desenr",
             [(1, 0xE0001251, 0, 0), (1, XCPT_PROCESS_TERMINATE, pt1, 0), (1, XCPT_UNWIND, des1, 1),
              (1, XCPT_PROCESS_TERMINATE, pt2, 1), (1, XCPT_UNWIND, des2, 1)]),
            ("UNWIND0_EN_AVISO", "unwind0_aviso",
             [(1, 0xE0001252, 0, 0), (1, XCPT_PROCESS_TERMINATE, pt1, 0), (1, XCPT_PROCESS_TERMINATE, pt2, 1),
              (1, XCPT_UNWIND, des2, 1)])):
        c = corrida(v)
        igual(f"{v}: llamadas", llamadas(c, caso), esperadas)
        igual(f"{v}: no vuelve", f"{caso}.raise" in c, False)
    c = corrida("SIN_BUCLE")
    igual("SIN_BUCLE: llamadas", llamadas(c, "sin_bucle"),
          [(1, 0xE0001243, 0, 0), (1, XCPT_PROCESS_TERMINATE, pt1, 0), (1, 0xE0001240, EH_NESTED_CALL, 0)])
    c = corrida("ANIDADA_SW")
    igual("ANIDADA_SW: llamadas", llamadas(c, "anidada_sw"),
          [(2, 0xE0001238, 0, 0), (2, 0xE0001239, EH_NESTED_CALL, 0), (1, 0xE0001239, 0, 0)])
    igual("ANIDADA_SW: raise", c.get("anidada_sw.raise"), ["0", "0"])
    igual("ANIDADA_SW: fs0", valor(c, "anidada_sw.fs0_es_r0"), 1)
    c = corrida("HILOS_FS")
    for k in ("crear2", "esperar2", "crear3", "esperar3", "h1_raise", "h2_raise", "h3_raise"):
        igual(f"HILOS_FS: {k}", valor(c, f"hilos_fs.{k}"), 0)
    for k in ("misma_ranura", "h1_fs0c", "h2_fs0c", "h3_fs0c", "h1_tid", "h2_tid", "h3_tid"):
        igual(f"HILOS_FS: {k}", valor(c, f"hilos_fs.{k}"), 1)
    c = corrida("UNWIND_AUSENTE")
    igual("UNWIND_AUSENTE: APIRET", valor(c, "unwind_ausente.apiret"), ERROR_INVALID_FUNCTION)
    igual("UNWIND_AUSENTE: llamadas", valor(c, "unwind_ausente.llamadas"), 0)
    igual("UNWIND_AUSENTE: fs0", valor(c, "unwind_ausente.fs0_es_r1"), 1)

    fines = {}
    for causa, numero in re.findall(r"motivo=xcpt causa=(\d+) numero=(0x[0-9A-Fa-f]+)", com2):
        k = (int(causa), int(numero, 16))
        fines[k] = fines.get(k, 0) + 1
    igual("COM2: fines de os2proc.xcpt_end", fines, FINES_XCPT)
    for texto, n in RECHAZOS.items():
        igual(f"COM2: «monitor: contexto rechazado {texto}»", com2.count(f"monitor: contexto rechazado {texto}"), n)

    for f in fallas:
        print(f"h7b_comprobar: {f}")
    print(f"h7b_comprobar: {'ok' if not fallas else f'{len(fallas)} fallas'}")
    return 1 if fallas else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
