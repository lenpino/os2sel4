#!/usr/bin/env python3
"""Normalization and comparison of S0 probe outputs (Spec S0, R4; D-158).

Usage:
  s0-compare.py <reference> <output>
      Compares an output (an ArcaOS file or the COM1 log of os2sel4, with
      other lines mixed in) with a normalized reference of
      test/fixtures/s0/. Exits with 0 if they match, 1 if they differ (with
      a diff) and 2 on a usage error or if the output has no line of the
      probe.
  s0-compare.py --normalizar <output> [--variante V]
      Writes the normalized form of an output (scripts/s0-collect.sh uses
      it for the references).
  Both accept --reglas <dir> (default test/s0/): the rules of probe P are
  in <dir>/<p>/reglas.txt, and --ocurrencia N: when the output holds several
  runs of the probe (one «cabecera» line each, as the COM1 log of os2sel4
  with DLLENT and DLLENTP), the Nth one (from 1); with several runs and no
  --ocurrencia it is a usage error.

Lines: «S0 <PROBE>.<case> <field>=<value>». Normalization:
  - the cases «cabecera» (version and CPU), «ctx» (references) and «fin»
    (ERRORLEVEL, which only S0.CMD writes) are always dropped;
  - «excluir <pattern>» drops the fields variable by nature;
    «excluir variable <pattern>» (Spec ST) drops them the same way here and
    also marks them as variable between two runs of os2sel4:
    scripts/compare-baseline.py does not compare only those (the other
    exclusions are compared exactly against the baseline);
  - «desvio <pattern> <value> # D-nnn» (Spec S9, R7): a documented
    deviation of os2sel4 from ArcaOS. When comparing an output with its
    reference, the field is not compared with the reference: the output must
    hold exactly <value> (or one of «<a>|<b>|…», Spec ST), and the field must
    appear in the output. Every line
    cites its decision; normalizing an ArcaOS output ignores these rules;
  - «minimo <pattern> # D-nnn» (Spec ST, R5): the same discipline as
    «desvio», for a field whose value in os2sel4 only has a lower bound, the
    field «pedido» of the same case (TIEMPO: the difference of QSV_MS_COUNT
    around DosSleep must be at least the requested milliseconds, with no
    upper bound). It fails without a cited decision, if the field or the
    «pedido» of its case is missing, or if the value is below it;
  - «direccion <pattern>» turns the value into a class: «cero»;
    «=hmod(<M>)» if it equals a «ctx hmod»; «en_modulo(<M>)» if it falls in
    a «ctx modulo» range [start, end); «en_pila» if it falls in the
    «ctx pila» range [base, top]; «otra» otherwise.
Patterns are fnmatch globs over «<case>.<field>». A line «[<VARIANT>]»
makes the following rules apply only to that variant (the output file
<PROBE>-<VARIANT>.TXT); «[BASE]» (Spec S10, R10) only to the output without
a variant (<PROBE>.TXT); «[*]» returns to every variant. The order of the
lines is kept: it is part of the observation (initialization order). The
current exclusions also apply to the reference, which may have been
collected with fewer rules (Spec S6b, E7: DLLENT without the order).
"""

import argparse
import difflib
import fnmatch
import re
import sys
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[1]
SIEMPRE_FUERA = ("cabecera", "ctx", "fin")
LINEA = re.compile(r'^S0 ([A-Z0-9_]+)\.([A-Za-z0-9_]+) ([A-Za-z0-9_]+)=(.*)$')


class ErrorUso(Exception):
    pass


def lineas_s0(texto):
    """(probe, case, field, value) of every S0 line, in order."""
    salida = []
    for linea in texto.splitlines():
        m = LINEA.match(linea.rstrip("\r"))
        if m:
            salida.append(m.groups())
    return salida


DESVIO = re.compile(r'desvio\s+(\S+)\s+(\S+)\s*#\s*(D-\d+)\b.*')
MINIMO = re.compile(r'minimo\s+(\S+)\s*#\s*(D-\d+)\b.*')


def aplica(seccion, variante):
    """True if the rules of section «[<seccion>]» apply to the output of variante:
    «*» to every output, «BASE» only to the output without a variant (Spec S10,
    R10), and any other name only to that variant."""
    return seccion == "*" or seccion == (variante or "BASE")


def leer_desvios(dir_reglas, sonda, variante, clase="desvio"):
    """(pattern, value, decision) of the «desvio» rules of a probe and variant;
    with clase «minimo», (pattern, None, decision) of the «minimo» rules."""
    ruta = Path(dir_reglas) / sonda.lower() / "reglas.txt"
    desvios = []
    vigente = "*"
    for n, linea in enumerate(ruta.read_text(encoding="utf-8").splitlines(), 1):
        linea = linea.strip()
        m = re.fullmatch(r'\[([A-Z0-9_*]+)\]', linea.split("#", 1)[0].strip())
        if m:
            vigente = m.group(1)
            continue
        if not linea.startswith(clase):
            continue
        if clase == "minimo":
            m = MINIMO.fullmatch(linea)
            if not m:
                raise ErrorUso(f"{ruta}:{n}: mínimo sin decisión («minimo <patrón> # D-nnn»): «{linea}»")
            regla = (m.group(1), None, m.group(2))
        else:
            m = DESVIO.fullmatch(linea)
            if not m:
                raise ErrorUso(f"{ruta}:{n}: desvío sin decisión («desvio <patrón> <valor> # D-nnn»): «{linea}»")
            regla = m.groups()
        if aplica(vigente, variante):
            desvios.append(regla)
    return desvios


def leer_reglas(dir_reglas, sonda, variante):
    """(address patterns, exclusion patterns) of a probe and variant."""
    ruta = Path(dir_reglas) / sonda.lower() / "reglas.txt"
    if not ruta.is_file():
        raise ErrorUso(f"la sonda {sonda} no tiene {ruta} (¿es dual?)")
    direcciones, excluidos = [], []
    vigente = "*"
    for n, linea in enumerate(ruta.read_text(encoding="utf-8").splitlines(), 1):
        if linea.strip().startswith(("desvio", "minimo")):
            continue   # leer_desvios
        linea = linea.split("#", 1)[0].strip()
        if not linea:
            continue
        m = re.fullmatch(r'\[([A-Z0-9_*]+)\]', linea)
        if m:
            vigente = m.group(1)
            continue
        partes = linea.split()
        if partes[:2] == ["excluir", "variable"] and len(partes) == 3:
            partes = ["excluir", partes[2]]
        if len(partes) != 2 or partes[0] not in ("direccion", "excluir"):
            raise ErrorUso(f"{ruta}:{n}: regla inválida «{linea}»")
        if not aplica(vigente, variante):
            continue
        (direcciones if partes[0] == "direccion" else excluidos).append(partes[1])
    return direcciones, excluidos


def leer_variables(dir_reglas, sonda, variante):
    """Patterns of the «excluir variable» rules of a probe and variant (Spec ST)."""
    ruta = Path(dir_reglas) / sonda.lower() / "reglas.txt"
    variables = []
    vigente = "*"
    for linea in ruta.read_text(encoding="utf-8").splitlines():
        linea = linea.split("#", 1)[0].strip()
        m = re.fullmatch(r'\[([A-Z0-9_*]+)\]', linea)
        if m:
            vigente = m.group(1)
            continue
        partes = linea.split()
        if partes[:2] == ["excluir", "variable"] and len(partes) == 3 and aplica(vigente, variante):
            variables.append(partes[2])
    return variables


def entero(valor):
    try:
        return int(valor, 16) if valor.lower().startswith("0x") else int(valor)
    except ValueError:
        return None


def contexto(lineas):
    """References of the «ctx» lines: hmods, module ranges and stack."""
    hmods, modulos, pila = [], [], None
    for _, caso, campo, valor in lineas:
        if caso != "ctx":
            continue
        partes = valor.strip('"').split()
        if campo == "hmod" and len(partes) == 2:
            hmods.append((partes[0], entero(partes[1])))
        elif campo == "modulo" and len(partes) == 3:
            modulos.append((partes[0], entero(partes[1]), entero(partes[2])))
        elif campo == "pila" and len(partes) == 2:
            pila = (entero(partes[0]), entero(partes[1]))
    return hmods, modulos, pila


def clase(v, ctx):
    hmods, modulos, pila = ctx
    if v is None:
        return "otra"
    if v == 0:
        return "cero"
    for nombre, h in hmods:
        if v == h:
            return f"=hmod({nombre})"
    for nombre, ini, fin in modulos:
        if ini is not None and fin is not None and ini <= v < fin:
            return f"en_modulo({nombre})"
    if pila and None not in pila and pila[0] <= v <= pila[1]:
        return "en_pila"
    return "otra"


def corridas(lineas):
    """Lines split into runs, each one starting at a «cabecera» line."""
    grupos = []
    for l in lineas:
        if l[1] == "cabecera" or not grupos:
            grupos.append([])
        grupos[-1].append(l)
    return grupos


def normalizar(texto, variante=None, dir_reglas=RAIZ / "test" / "s0", sonda=None, ocurrencia=None, desvios=False):
    """Normalized lines of the probe (the only one in the text, or sonda).

    With desvios (comparison of an os2sel4 output), a field of a «desvio»
    rule becomes «desvio(D-nnn)» if it holds the documented value.
    """
    lineas = lineas_s0(texto)
    sondas = sorted({l[0] for l in lineas})
    if sonda is None:
        if len(sondas) != 1:
            raise ErrorUso(f"se esperaba una sonda y hay {len(sondas)}: {' '.join(sondas)}")
        sonda = sondas[0]
    lineas = [l for l in lineas if l[0] == sonda]
    if not lineas:
        raise ErrorUso(f"la salida no tiene líneas de {sonda}")
    grupos = corridas(lineas)
    if ocurrencia is not None:
        if not 1 <= ocurrencia <= len(grupos):
            raise ErrorUso(f"la salida tiene {len(grupos)} corridas de {sonda}, no la {ocurrencia}")
        lineas = grupos[ocurrencia - 1]
    elif len(grupos) > 1:
        raise ErrorUso(f"la salida tiene {len(grupos)} corridas de {sonda}: use --ocurrencia")
    direcciones, excluidos = leer_reglas(dir_reglas, sonda, variante)
    reglas_desvio = leer_desvios(dir_reglas, sonda, variante) if desvios else []
    reglas_minimo = leer_desvios(dir_reglas, sonda, variante, "minimo") if desvios else []
    pedidos = {caso: entero(valor) for _, caso, campo, valor in lineas if campo == "pedido"}
    vistos = set()
    ctx = contexto(lineas)
    salida = []
    for s, caso, campo, valor in lineas:
        clave = f"{caso}.{campo}"
        if caso in SIEMPRE_FUERA or any(fnmatch.fnmatchcase(clave, p) for p in excluidos):
            continue
        d = next((r for r in reglas_desvio if fnmatch.fnmatchcase(clave, r[0])), None)
        mn = next((r for r in reglas_minimo if fnmatch.fnmatchcase(clave, r[0])), None)
        if mn is not None:
            vistos.add(mn[0])
            if pedidos.get(caso) is None:
                raise ErrorUso(f"el mínimo «{mn[0]}» ({mn[2]}) no tiene «pedido» en el caso {caso}")
            v = entero(valor)
            valor = (f"minimo({mn[2]})" if v is not None and v >= pedidos[caso]
                     else f"{valor} (minimo {mn[2]}: se esperaba >= {pedidos[caso]})")
        elif d is not None:
            vistos.add(d[0])
            valor = (f"desvio({d[2]})" if valor in d[1].split("|")
                     else f"{valor} (desvio {d[2]}: se esperaba {d[1]})")
        elif any(fnmatch.fnmatchcase(clave, p) for p in direcciones):
            valor = clase(entero(valor), ctx)
        salida.append(f"S0 {s}.{caso} {campo}={valor}")
    for patron, _, decision in reglas_desvio:
        if patron not in vistos:
            raise ErrorUso(f"el campo del desvío «{patron}» ({decision}) no aparece en la salida")
    for patron, _, decision in reglas_minimo:
        if patron not in vistos:
            raise ErrorUso(f"el campo del mínimo «{patron}» ({decision}) no aparece en la salida")
    return sonda, salida


def filtrar_referencia(lineas, dir_reglas, sonda, variante):
    """Reference lines without the fields that the current rules exclude; a
    field of a «desvio» rule becomes «desvio(D-nnn)» (Spec S9, R7)."""
    _, excluidos = leer_reglas(dir_reglas, sonda, variante)
    reglas_desvio = leer_desvios(dir_reglas, sonda, variante)
    reglas_minimo = leer_desvios(dir_reglas, sonda, variante, "minimo")
    salida = []
    for l in lineas:
        m = LINEA.match(l)
        if m and any(fnmatch.fnmatchcase(f"{m.group(2)}.{m.group(3)}", p) for p in excluidos):
            continue
        d = next((r for r in reglas_desvio if m and fnmatch.fnmatchcase(f"{m.group(2)}.{m.group(3)}", r[0])), None)
        mn = next((r for r in reglas_minimo if m and fnmatch.fnmatchcase(f"{m.group(2)}.{m.group(3)}", r[0])), None)
        if mn is not None:
            l = f"S0 {m.group(1)}.{m.group(2)} {m.group(3)}=minimo({mn[2]})"
        elif d is not None:
            l = f"S0 {m.group(1)}.{m.group(2)} {m.group(3)}=desvio({d[2]})"
        salida.append(l)
    return salida


def leer_referencia(ruta):
    """Probe, variant and lines of a normalized reference."""
    ruta = Path(ruta)
    m = re.fullmatch(r'([A-Z0-9_]+)(?:-([A-Z0-9_]+))?', ruta.stem)   # Spec H7b, R1: «_» in a variant (QUITAR_MEDIO)
    if not m:
        raise ErrorUso(f"nombre de referencia inválido «{ruta.name}» (use <SONDA>[-<VARIANTE>].txt)")
    lineas = [l for l in ruta.read_text(encoding="utf-8").splitlines() if l and not l.startswith("#")]
    return m.group(1), m.group(2), lineas


def main(argv):
    p = argparse.ArgumentParser(description="Normaliza y compara salidas de sondas de S0.")
    p.add_argument("--normalizar", action="store_true")
    p.add_argument("--variante")
    p.add_argument("--reglas", default=str(RAIZ / "test" / "s0"))
    p.add_argument("--ocurrencia", type=int)
    p.add_argument("archivos", nargs="+")
    a = p.parse_args(argv)
    try:
        if a.normalizar:
            if len(a.archivos) != 1:
                raise ErrorUso("--normalizar recibe un archivo")
            texto = Path(a.archivos[0]).read_text(encoding="latin-1")
            _, lineas = normalizar(texto, a.variante, a.reglas, ocurrencia=a.ocurrencia)
            print("\n".join(lineas))
            return 0
        if len(a.archivos) != 2:
            raise ErrorUso("uso: s0-compare.py <referencia> <salida>")
        sonda, variante, esperado = leer_referencia(a.archivos[0])
        esperado = filtrar_referencia(esperado, a.reglas, sonda, variante)
        texto = Path(a.archivos[1]).read_text(encoding="latin-1")
        _, obtenido = normalizar(texto, variante, a.reglas, sonda, a.ocurrencia, desvios=True)
    except (ErrorUso, OSError) as e:
        print(f"s0-compare: {e}", file=sys.stderr)
        return 2
    if obtenido == esperado:
        print(f"s0-compare: {Path(a.archivos[0]).name}: {len(esperado)} líneas iguales")
        return 0
    sys.stdout.writelines(difflib.unified_diff(
        [l + "\n" for l in esperado], [l + "\n" for l in obtenido],
        fromfile=a.archivos[0], tofile=a.archivos[1]))
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
