#!/usr/bin/env python3
"""Checks the own tests of the image h7b (Spec H7b, R1; test/h7b/README.md).

Usage: h7b_comprobar.py <com1.log> <serial.log (COM2)> [<directory>]

With a directory, it also writes there the files that the files server
dumped on COM2 (OS2_FILES_VOLCADO, Spec H7b, R2: VIOKBDP.TXT), as
scripts/h6bk_comprobar.py does.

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
from pathlib import Path

from h6bk_comprobar import volcados

# bsedos.h (docs/fuentes.md, «Procesos, handles, pipes y excepciones»).
TC_EXIT = 0
NO_ERROR = 0                                         # bseerr.h
TC_EXCEPTION = 4
# bsexcpt.h.
XCPT_PROCESS_TERMINATE = 0xC0010001
XCPT_UNWIND = 0xC0000026
EH_UNWINDING = 0x02
EH_EXIT_UNWIND = 0x04
EH_NONCONTINUABLE = 0x01
EH_NESTED_CALL = 0x10
# bseerr.h.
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
MASCARA_ES = 0x3              # the normal result and ES unchanged (xp_es_raise, xp_es_unwind)
MASCARA_VMCALL = 0xF          # EBX, ESI, EDI and EBP
# The exception numbers that the probes raise (test/s0/excepciones/excepciones.c
# and test/h7b/xcprueba.c).
XCPT_USUARIO = 0xE0001234
# bsexcpt.h, the access fault, and the exit code of the handler of the access
# faults of EXCEPCIONES (S0_XCPT_SALIDA, test/s0/lib/s0.h).
XCPT_ACCESS_VIOLATION = 0xC0000005
XCPT_ILLEGAL_INSTRUCTION = 0xC000001C
XCPT_INTEGER_DIVIDE_BY_ZERO = 0xC000009B
XCPT_BREAKPOINT = 0xC000009F
S0_XCPT_SALIDA = 99
CAUSA_PILA = 5                                       # os2proc.xcpt_end and kind 7 (Spec H7b, R2)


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
    "ANIDADA_SW": SALIDA,
    "UNWIND_AUSENTE": EXCEPCION(XCPT_UNWIND),        # R3: OBS DESENR_AUSENTE; TC_EXCEPTION is INF
    "RECHAZO_LDT_CS": SALIDA, "RECHAZO_LDT_SS": SALIDA, "RECHAZO_LDT_DS": SALIDA,   # PROV (1 December 2026)
    "HILOS_FS": SALIDA,
    "VIOKBDP": (TC_EXIT, S0_XCPT_SALIDA),           # R2: its handler ends with 99 (lib/xcpt.c)
    # Conditions 1 and 2 of 2 December 2026: the first codes always.
    "REENT_AV_DES": EXCEPCION(0xE0001250), "REENT_DESENR": EXCEPCION(0xE0001251),
    "UNWIND0_EN_AVISO": EXCEPCION(0xE0001252),
    # Spec H7b, R2: invalid frames [PROV, D-299] and a delivery on a 16-bit stack.
    "MARCO_MEMORIA": EXCEPCION(XCPT_ILLEGAL_INSTRUCTION), "PILA16_CORTA": EXCEPCION(XCPT_ILLEGAL_INSTRUCTION),
    "PILA16_LIMITE": EXCEPCION(XCPT_ILLEGAL_INSTRUCTION), "PILA16_MEMORIA": EXCEPCION(XCPT_ILLEGAL_INSTRUCTION),
    "PILA16_ENTREGA": EXCEPCION(XCPT_ILLEGAL_INSTRUCTION),
    # Spec H7b, R2: the faults of the hardware, delivered.
    "BUSCAR": EXCEPCION(XCPT_ACCESS_VIOLATION),     # OBS HIJO_BUSCAR: 4 and 5
    "CONTINUAR": SALIDA, "PILA": SALIDA, "ANIDADA": SALIDA,
    # Spec H7b, R3: an empty chain (OBS SINMAN_ACC), PADRE itself and INT 3 continued.
    "DIRECTO": EXCEPCION(XCPT_ACCESS_VIOLATION), "PADRE": SALIDA, "INT3": SALIDA,
    "DOSEXIT": (TC_EXIT, 42), "DOSEXIT_HILO": SALIDA, "RETORNO": SALIDA,   # OBS HIJO_DOSEXIT; the parents
    "DESENR_AUSENTE": EXCEPCION(XCPT_UNWIND),        # OBS code 0026; TC_EXCEPTION is INF
    "SALIDA_REENT": (TC_EXIT, 60), "SALIDA_FALLA": (TC_EXIT, 60),          # PROV: the first cause
    "SALIDA_RANURA": SALIDA,
    # Review of ES before R4: the four entries with an ES that cannot be written.
    "ES_RAISE": SALIDA, "ES_UNWIND": SALIDA, "ES_SALIDA": (TC_EXIT, 60), "ES_ARRANQUE": SALIDA,
    # R4: the handler of lib/xcpt.c ends PNULO1 with 99 (OBS: errorlevel 99).
    "PNULO0": SALIDA, "PNULO1": (TC_EXIT, S0_XCPT_SALIDA), "SENALES": SALIDA,
    "TERM_EXIT": (TC_EXIT, 61), "TERM_FALLA": EXCEPCION(XCPT_ACCESS_VIOLATION), "TERM_OTRO": (TC_EXIT, 63),
    **{v: (TC_EXIT, S0_XCPT_SALIDA) for v in ("LEER0", "RESERVADO", "SOLOLECTURA", "SEL_LIBRE", "SEL_RESERVADO",
                                              "SEL_GDT", "SEL_LIMITE", "SEL_SOLOLECTURA", "DIVISION", "ILEGAL",
                                              "PRIVILEGIADA")},
}

# Ends of os2proc.xcpt_end in COM2: (cause, number), with how many of each.
FINES_XCPT = {
    (CAUSA_SIN_RESOLVER, XCPT_USUARIO): 6,           # NOCONT, DIRECTO_USR, NOCONT_HIJO; in PADRE (R3) SINMAN_USR, SINMAN_NOCONT, HIJO_NOCONT
    (CAUSA_SIN_RESOLVER, XCPT_ACCESS_VIOLATION): 3,  # BUSCAR (R2); HIJO_BUSCAR in PADRE and TERM_FALLA (R3)
    (CAUSA_SIN_RESOLVER, XCPT_UNWIND): 2,            # DESENR_AUSENTE and UNWIND_AUSENTE (R3)
    (CAUSA_PILA, XCPT_ILLEGAL_INSTRUCTION): 4,       # MARCO_MEMORIA, PILA16_CORTA, PILA16_LIMITE, PILA16_MEMORIA (R2)
    (CAUSA_CONTEXTO, XCPT_ILLEGAL_INSTRUCTION): 1,   # PILA16_ENTREGA: continuing with SS of the LDT (R2)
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
# Faults with an empty chain, ended by os2 without delivery (decisions 1 and 6 of R2): number, how many.
FINES_EXCEPCION = {
    XCPT_ACCESS_VIOLATION: 2,                        # DIRECTO, SINMAN_ACC (R3)
    XCPT_INTEGER_DIVIDE_BY_ZERO: 1,                  # SINMAN_DIV (R3)
    XCPT_BREAKPOINT: 1,                              # SINMAN_INT3 (R3)
}
# Rejections of monitor.context in COM2 (monitor/monitor.c).
RECHAZOS = {"motivo=selector seg=cs": 3, "motivo=selector seg=ss": 3, "motivo=selector seg=ds": 2,
            "motivo=ilegible": 1}
# Invalid frames (monitor/monitor.c, Spec H7b, R2).
MARCOS = {"monitor: marco invalido motivo=memoria": 2, "monitor: marco invalido motivo=sp": 1,
          "monitor: marco invalido motivo=limite": 1}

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
    if len(argv) not in (3, 4):
        print(__doc__)
        return 2
    if len(argv) == 4:
        try:
            dumps, _ = volcados(Path(argv[2]).read_bytes().replace(b"\r\n", b"\n"))
        except EOFError:
            dumps = {}
        for nombre, cuerpo in dumps.items():
            Path(argv[3], nombre).write_bytes(cuerpo)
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
    igual("UNWIND_AUSENTE: no vuelve", "unwind_ausente.apiret" in c, False)
    igual("UNWIND_AUSENTE: llamadas", llamadas(c, "unwind_ausente"), [])
    # R3, a normal exit: the notices and unwinds of D-303 (2) with the bound of D-303 (4) [PROV].
    igual("SALIDA_REENT: llamadas", llamadas(corrida("SALIDA_REENT"), "salida_reent"),
          [(1, XCPT_PROCESS_TERMINATE, pt1, 0), (1, XCPT_PROCESS_TERMINATE, pt2, 1), (1, XCPT_UNWIND, des2, 1)])
    igual("SALIDA_FALLA: llamadas", llamadas(corrida("SALIDA_FALLA"), "salida_falla"),
          [(1, XCPT_PROCESS_TERMINATE, pt1, 0), (1, 0xE0001240, EH_NESTED_CALL, 0)])
    c = corrida("SALIDA_RANURA")
    for k, n in (("crear2", 0), ("crear3", 0), ("misma_ranura", 1), ("llamadas2", 3), ("llamadas3", 5)):
        igual(f"SALIDA_RANURA: {k}", valor(c, f"salida_ranura.{k}"), n)
    igual("SALIDA_RANURA: llamadas", llamadas(c, "salida_ranura"),
          [(1, XCPT_PROCESS_TERMINATE, pt1, 0), (1, XCPT_PROCESS_TERMINATE, pt2, 1), (1, XCPT_UNWIND, des2, 1),
           (1, XCPT_PROCESS_TERMINATE, pt1, 0), (1, XCPT_UNWIND, des1, 1)])
    # Review of ES before R4.
    for v, caso, esperadas in (("ES_RAISE", "es_raise", [(1, 0xE0001260, 0, 0)]),
                               ("ES_UNWIND", "es_unwind", [(1, XCPT_UNWIND, EH_UNWINDING, 0)])):
        c = corrida(v)
        igual(f"{v}: resultado y ES", valor(c, f"{caso}.mascara"), MASCARA_ES)
        igual(f"{v}: llamadas", llamadas(c, caso), esperadas)
    igual("ES_SALIDA: llamadas", llamadas(corrida("ES_SALIDA"), "es_salida"),
          [(1, XCPT_PROCESS_TERMINATE, pt1, 0), (1, XCPT_UNWIND, des1, 1)])
    # R3: thread 1 restarted for the exit routines has an empty chain, however the process ended.
    com1 = open(argv[1], encoding="latin-1").read()
    igual("XCTERM: fs:[0] y TID de la rutina de salida",
          re.findall(r"^S0 XCTERM\.term (\w+)=(\d+)", com1, re.M), [("tid", "1"), ("fs0_fin", "1")] * 3)
    igual("ES_ARRANQUE: el EXE arranca con el ES que dejó la DLL",
          re.findall(r"^S0 ESINIT\.arranque (\w+)=(\d+)", com1, re.M), [("dll", "1"), ("es_es_cs", "1")])
    # Deviation (D-106; D-303, 6): the other threads end without a notice; reglas.txt excludes these cases.
    igual("DOSEXIT_HILO: avisos a otros hilos",
          re.findall(r"^S0 EXCEPCIONES\.(hijo_(?:hproceso_h1|hproc1_h2|huno_vivo_h2)_\w+)", com1, re.M), [])

    fines = {}
    for causa, numero in re.findall(r"motivo=xcpt causa=(\d+) numero=(0x[0-9A-Fa-f]+)", com2):
        k = (int(causa), int(numero, 16))
        fines[k] = fines.get(k, 0) + 1
    igual("COM2: fines de os2proc.xcpt_end", fines, FINES_XCPT)
    fines = {}
    for numero in re.findall(r"motivo=excepcion tipo=\d+ numero=(0x[0-9A-Fa-f]+)", com2):
        fines[int(numero, 16)] = fines.get(int(numero, 16), 0) + 1
    igual("COM2: fines de una falla con la cadena vacía", fines, FINES_EXCEPCION)
    for texto, n in RECHAZOS.items():
        igual(f"COM2: «monitor: contexto rechazado {texto}»", com2.count(f"monitor: contexto rechazado {texto}"), n)

    for texto, n in MARCOS.items():
        igual(f"COM2: «{texto}»", com2.count(texto), n)
    # PILA16_MEMORIA: the invalid frame of a 16-bit stack (SS with its base, not the flat 0).
    igual("COM2: marco inválido por memoria con la base de un segmento de 16 bits",
          len(re.findall(r"monitor: marco invalido motivo=memoria ss_base=0x[1-9a-f][0-9a-f]* esp=0x8000\b", com2)), 1)
    c = corrida("PILA16_MEMORIA")
    igual("PILA16_MEMORIA: el hilo 2 cargó SS", valor(c, "pila16_memoria.cargado"), 1)
    igual("PILA16_MEMORIA: DosFreeMem", valor(c, "pila16_memoria.free"), NO_ERROR)
    igual("PILA16_MEMORIA: el proceso no siguió", valor(c, "pila16_memoria.no_termino"), None)
    c = corrida("PILA16_ENTREGA")
    for k in ("ctx_ss_es_sel", "ctx_cs_plano", "marco_bajo_sp", "ctx_bajo_sp", "ss_entrada_plano", "cs_entrada_plano"):
        igual(f"PILA16_ENTREGA: {k}", valor(c, f"pila16.{k}"), 1)
    igual("PILA16_ENTREGA: ctx_esp, el ESP de la falla", valor(c, "pila16.ctx_esp"), 0xABCD8000)
    igual("PILA16_ENTREGA: número", valor(c, "pila16.num"), XCPT_ILLEGAL_INSTRUCTION)

    for f in fallas:
        print(f"h7b_comprobar: {f}")
    print(f"h7b_comprobar: {'ok' if not fallas else f'{len(fallas)} fallas'}")
    return 1 if fallas else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
