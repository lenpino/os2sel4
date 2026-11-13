#!/usr/bin/env python3
"""Comparison of the output of hito 5 with the ArcaOS reference (Spec H5, R3).

Usage:
  h5-compare.py <reference> --arcaos <run>
      Compares a run on ArcaOS (a directory with SALIDA.TXT and RESULTADO.TXT,
      as HITO5.CMD leaves them) with the reference (the same two files).
  h5-compare.py <reference> --os2sel4 <com1> <com2> [--corridas N]
      Compares a run on os2sel4 (the logs of COM1 and COM2, with other lines
      mixed in) with the reference. With --corridas N (default 1; Spec H5,
      «H5b: aceptación», extends decision 4 of H5a), the logs hold N runs of
      the program in the same boot: COM1 holds the lines of the reference N
      times, and COM2 N complete sequences, each with its own PID; one
      missing, one too many or one with a code other than 0 is a difference.
Exits with 0 if they match, 1 if they differ (one line per difference) and 2
on a usage error or a file that cannot be read.

The program writes no line per thread and the order of the records of
HITO5.DAT is not compared, so nothing here depends on the order of the
threads. Required:
  - in both modes, before the summary, the diagnostic line of D-259 (3),
    «hito5: esperas cero=<a> invalido=<b>», in that exact format and with
    a + b equal to the threads of the summary; a and b depend on the
    scheduling, so they are not compared (they are printed on success);
  - in the reference and in an ArcaOS run: exactly the diagnostic line, the
    summary and then the line of the DLL, code 0 and a HITO5.DAT of 210361
    bytes;
  - in os2sel4: the diagnostic line, the summary and then the line of the
    DLL in COM1, because
    DosWrite works inside a termination routine on ArcaOS and on os2sel4
    (D-250, case 10, and test-s13; this makes the warning of D-228 precise);
    and, in COM2, one «os2: terminacion pid=<p> modulo=HITO5 hmod=<h>», not
    interrupted, then «os2: terminacion pid=<p> rutinas=<k>» with k equal to
    the routines logged for p, then «os2: fin pid=<p> motivo=exit codigo=0»,
    and no «os2: terminacion falla».
"""

import argparse
import re
import sys
from pathlib import Path

RESUMEN = "hito5: hilos=4 registros=4000 bytes=210361 dll=ok"
TERMINACION = "hito5.dll: terminacion"
CODIGO = "hito5: codigo=0"
DAT = "hito5: dat=210361"
PREFIJO_EXE = "hito5: "
PREFIJO_DLL = "hito5.dll: "
# D-259 (3): the waits that gave 0 and the ones that gave 309 with the done
# flag of the thread set; their sum is the number of threads of the summary.
HILOS = int(re.search(r"hilos=(\d+)", RESUMEN).group(1))
DIAGNOSTICO = re.compile(r"hito5: esperas cero=(\d+) invalido=(\d+)")
DIAGNOSTICO_OK = f"hito5: esperas <a+b={HILOS}>"

COM2_RUTINA = re.compile(r"^os2: terminacion pid=(\d+) modulo=(\S+) hmod=(\d+)( interrumpida)?$")
COM2_CUENTA = re.compile(r"^os2: terminacion pid=(\d+) rutinas=(\d+)$")
COM2_FIN = re.compile(r"^os2: fin pid=(\d+) (motivo=.*)$")
COM2_FALLA = "os2: terminacion falla"
FIN_CORRECTO = "motivo=exit codigo=0"


def lineas(ruta):
    """The lines of a file, without their ends (CR LF on ArcaOS)."""
    return Path(ruta).read_text(encoding="utf-8", errors="replace").splitlines()


def de_hito5(texto):
    """The lines written by the program or its DLL, in order. A well-formed
    diagnostic line with a + b = HILOS becomes DIAGNOSTICO_OK, so its values
    are not compared; any other keeps its text and differs."""
    return [DIAGNOSTICO_OK if diagnostico(l) else l for l in texto if l.startswith((PREFIJO_EXE, PREFIJO_DLL))]


def diagnostico(linea):
    """(a, b) of a valid diagnostic line of D-259, or None."""
    m = DIAGNOSTICO.fullmatch(linea)
    if m is None or int(m.group(1)) + int(m.group(2)) != HILOS:
        return None
    return int(m.group(1)), int(m.group(2))


def esperas(texto):
    """The (a, b) of every valid diagnostic line, in order."""
    return [d for d in map(diagnostico, texto) if d is not None]


def comprobar_corrida(nombre, salida, resultado):
    """Differences of a run with HITO5.CMD from what Spec H5 requires."""
    errores = []
    if de_hito5(salida) != [DIAGNOSTICO_OK, RESUMEN, TERMINACION]:
        errores.append(f"{nombre}: SALIDA.TXT no tiene la línea de diagnóstico (formato exacto y a + b = {HILOS}), "
                       f"el resumen y la línea de la DLL: {[l for l in salida if l.startswith(PREFIJO_EXE)]}")
    if resultado != [CODIGO, DAT]:
        errores.append(f"{nombre}: RESULTADO.TXT no tiene el código 0 y el tamaño esperado: {resultado}")
    return errores


def comparar_arcaos(ref_salida, ref_resultado, dir_corrida):
    """Differences of an ArcaOS run from the reference."""
    corrida = Path(dir_corrida)
    salida = lineas(corrida / "SALIDA.TXT")
    resultado = lineas(corrida / "RESULTADO.TXT")
    errores = comprobar_corrida("corrida", salida, resultado)
    if de_hito5(salida) != de_hito5(ref_salida):
        errores.append(f"la salida difiere de la referencia: {de_hito5(salida)}")
    if resultado != ref_resultado:
        errores.append(f"el resultado difiere de la referencia: {resultado}")
    return errores


def comprobar_com2(com2, corridas=1):
    """Differences of the COM2 log of os2sel4 from D-228 and D-147, with
    `corridas` runs of the program."""
    errores = [f"COM2: {l}" for l in com2 if l.startswith(COM2_FALLA)]
    rutinas = []
    cuentas = []
    fines = []
    for i, l in enumerate(com2):
        m = COM2_RUTINA.match(l)
        if m:
            rutinas.append((i, m.group(1), m.group(2), m.group(4)))
        m = COM2_CUENTA.match(l)
        if m:
            cuentas.append((i, m.group(1), int(m.group(2))))
        m = COM2_FIN.match(l)
        if m:
            fines.append((i, m.group(1), m.group(2)))

    hito5 = [r for r in rutinas if r[2] == "HITO5"]
    if len(hito5) != corridas:
        errores.append(f"COM2: se esperaban {corridas} terminaciones de HITO5 y hay {len(hito5)}")
        return errores
    pids = [r[1] for r in hito5]
    if len(set(pids)) != corridas:
        errores.append(f"COM2: las terminaciones de HITO5 no tienen PID distintos: {pids}")
        return errores
    for i_rutina, pid, _, interrumpida in hito5:
        errores += comprobar_secuencia(i_rutina, pid, interrumpida, rutinas, cuentas, fines)
    return errores


def comprobar_secuencia(i_rutina, pid, interrumpida, rutinas, cuentas, fines):
    """Differences of the sequence of the run with PID pid, whose termination
    of HITO5 is at line i_rutina of COM2."""
    errores = []
    if interrumpida:
        errores.append("COM2: la terminación de HITO5 fue interrumpida")

    del_pid = [r for r in rutinas if r[1] == pid]
    cuenta = [c for c in cuentas if c[1] == pid]
    if len(cuenta) != 1:
        errores.append(f"COM2: se esperaba una línea rutinas= del pid {pid} y hay {len(cuenta)}")
    else:
        if cuenta[0][2] != len(del_pid):
            errores.append(f"COM2: rutinas={cuenta[0][2]}, con {len(del_pid)} rutinas registradas")
        if cuenta[0][0] < i_rutina:
            errores.append("COM2: la línea rutinas= está antes de la terminación de HITO5")

    fin = [f for f in fines if f[1] == pid]
    if len(fin) != 1:
        errores.append(f"COM2: se esperaba un fin del pid {pid} y hay {len(fin)}")
        return errores
    if fin[0][2] != FIN_CORRECTO:
        errores.append(f"COM2: el fin del pid {pid} es «{fin[0][2]}», no «{FIN_CORRECTO}»")
    if fin[0][0] < i_rutina or (len(cuenta) == 1 and fin[0][0] < cuenta[0][0]):
        errores.append("COM2: el fin está antes de las líneas de terminación")
    return errores


def comparar_os2sel4(ref_salida, com1, com2, corridas=1):
    """Differences of `corridas` os2sel4 runs from the reference."""
    errores = []
    if de_hito5(com1) != de_hito5(ref_salida) * corridas:
        errores.append(f"COM1: las líneas de hito5 difieren de {corridas} veces la referencia: {de_hito5(com1)}")
    return errores + comprobar_com2(com2, corridas)


def main(argv=None):
    ap = argparse.ArgumentParser(description="Compara una corrida de hito5 con la referencia de ArcaOS.")
    ap.add_argument("referencia", help="directorio con SALIDA.TXT y RESULTADO.TXT de ArcaOS")
    modo = ap.add_mutually_exclusive_group(required=True)
    modo.add_argument("--arcaos", metavar="DIR", help="directorio de otra corrida en ArcaOS")
    modo.add_argument("--os2sel4", nargs=2, metavar=("COM1", "COM2"), help="registros de la corrida en os2sel4")
    ap.add_argument("--corridas", type=int, metavar="N", help="corridas del programa en os2sel4 (por omisión 1)")
    args = ap.parse_args(argv)
    if args.corridas is not None and (args.arcaos or args.corridas < 1):
        ap.error("--corridas va con --os2sel4 y es al menos 1")

    try:
        ref_salida = lineas(Path(args.referencia) / "SALIDA.TXT")
        ref_resultado = lineas(Path(args.referencia) / "RESULTADO.TXT")
        errores = comprobar_corrida("referencia", ref_salida, ref_resultado)
        if args.arcaos:
            errores += comparar_arcaos(ref_salida, ref_resultado, args.arcaos)
            salida = lineas(Path(args.arcaos) / "SALIDA.TXT")
        else:
            salida = lineas(args.os2sel4[0])
            errores += comparar_os2sel4(ref_salida, salida, lineas(args.os2sel4[1]), args.corridas or 1)
    except OSError as e:
        print(f"h5-compare: {e}", file=sys.stderr)
        return 2

    for e in errores:
        print(f"h5-compare: {e}", file=sys.stderr)
    if errores:
        return 1
    # D-259 (3): the values of the diagnostic lines, for information only.
    valores = ", ".join(f"cero={c} invalido={i}" for c, i in esperas(salida))
    print(f"h5-compare: OK (esperas: referencia {', '.join(f'cero={c} invalido={i}' for c, i in esperas(ref_salida))}; "
          f"corrida {valores})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
