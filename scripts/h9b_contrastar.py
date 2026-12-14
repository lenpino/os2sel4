#!/usr/bin/env python3
"""Host contrast of the H9b manifests (Spec H9, «H9b», «Probe and manifest»;
D-318, precision of 11 December 2026; D-332, 1).

Manifests:
  oracle      H9BOS2.EXE in ArcaOS, H9b R1 (docs/investigacion/h9/
              2026-12-11-h9b-r1/H9B-A.TXT, cases 1 to 4 and 6, and H9B-B.TXT,
              case 5): lines «H9B <id> …» with APIRETs.
  OS/2 (B)    H9BOS2.EXE in the image h9b: the same lines, on COM1.
  native      h9bnc in the image h9bn (A and B): lines «H9BN <id> …» with
              neutral statuses, on COM2.

Rules (Spec H9, «H9b», and the instruction of R3):
  * B OS/2 = oracle, except ulAction of the failed opens (ArcaOS leaves an
    unrelated value; os2sel4 does not write it). Since H9c R3 (D-334, 12) the
    volume is read/write, and case 5 (an open of E:\\H9A.TXT for writing) must
    match the oracle too. --solo-lectura restores the expected difference of
    case 5 of H9b, for the runs of H9b R3 (read-only) that the host tests of
    the verifiers use (test/host/test_h9_verificadores.py).
  * A native = B native, every field.
  * B native = B OS/2 once the neutral statuses are translated with the map
    of api/doscalls.toml (DosOpen, DosRead, DosClose; the default translation
    of api/errors.toml; the convert_errors of DosOpen for a reason of
    lib/os2name); action only when the open succeeded.

Usage:
  h9b_contrastar.py os2 <com1 of h9b>          B OS/2 against the oracle
  h9b_contrastar.py nativo <com2 of h9bn>      the native manifest, complete
  h9b_contrastar.py todos --os2-b F --nativo-a F --nativo-b F
  h9b_contrastar.py medidas <com2 of h9bn>     the measurements of D-324
Exits with 1 if a rule fails. Prints one line per check.
"""

import argparse
import re
import statistics
import sys
import tomllib
from pathlib import Path

RAIZ = Path(__file__).resolve().parent.parent
ORACULO = RAIZ / "docs/investigacion/h9/2026-12-11-h9b-r1"
CAMPOS = ("name", "chunk", "open", "action", "read", "reads", "close", "size", "sha256")
LINEA = re.compile(r'^(H9BN?) (\S+) name="([^"]*)" chunk=(\d+) open=(\S+) action=(0x[0-9A-F]{8}) read=(\S+) '
                   r'reads=(\d+) close=(\S+) size=(\d+)(?: limit=1)? sha256=([0-9a-f]{64})\s*$')
EXPECTED_DIFFERENCE = "5.escritura"   # only with --solo-lectura (the read-only runs of H9b)


def leer_manifiesto(ruta, prefijo):
    """{id: {campo: valor}}, every case id in the order read (a repeated id
    appears twice), the count of lines and the number of the line «fin».
    The dictionary keeps the last line of a repeated id; repetidos() says
    which ids repeat, and every command treats one as an error (BUG-020)."""
    casos, orden, lineas, fin = {}, [], 0, None
    for bruta in Path(ruta).read_bytes().decode("latin-1").splitlines():
        linea = bruta.strip("\r")
        if not linea.startswith(prefijo + " "):
            continue
        m = LINEA.match(linea)
        if m and m.group(1) == prefijo:
            lineas += 1
            valores = dict(zip(CAMPOS, m.groups()[2:]))
            casos[m.group(2)] = valores
            orden.append(m.group(2))
        elif linea.startswith(prefijo + " fin lineas="):
            lineas += 1
            fin = int(linea.split("=")[1])
        elif linea.startswith(prefijo + " inicio "):
            lineas += 1
    return casos, orden, lineas, fin


def repetidos(orden):
    """The case ids that appear more than once, in the order of their first appearance."""
    vistos, rep = set(), []
    for i in orden:
        if i in vistos and i not in rep:
            rep.append(i)
        vistos.add(i)
    return rep


class Mapa:
    """The map of api/doscalls.toml and api/errors.toml, for DosOpen, DosRead and DosClose."""

    def __init__(self):
        errores = tomllib.loads((RAIZ / "api/errors.toml").read_text())
        dos = tomllib.loads((RAIZ / "api/doscalls.toml").read_text())
        self.valor = {e["name"]: e["value"] for e in errores["error"]}
        self.omision = {t["status"]: t["apiret"] for t in errores.get("status_map", [])}
        self.exp = {e["name"]: e for e in dos["export"]}
        convertir = {}
        for p in self.exp["DosOpen"]["params"]:
            convertir.update(p.get("convert_errors", {}))
        self.motivos = convertir

    def apiret(self, api, estado):
        if estado == "-":
            return "-"
        if estado == "OK":
            return "0"
        if estado.startswith("os2name:"):
            return str(self.valor[self.motivos[estado.split(":", 1)[1]]])
        nombre = self.exp[api].get("status_map", {}).get(estado, self.omision.get(estado))
        if nombre is None:
            return f"?{estado}"
        return str(self.valor[nombre])

    def traducir(self, caso):
        t = dict(caso)
        t["open"] = self.apiret("DosOpen", caso["open"])
        t["read"] = self.apiret("DosRead", caso["read"])
        t["close"] = self.apiret("DosClose", caso["close"])
        return t


class Resultado:
    def __init__(self):
        self.rc = 0

    def ok(self, texto):
        print(f"ok     {texto}")

    def falla(self, texto):
        print(f"FALLA  {texto}")
        self.rc = 1

    def nota(self, texto):
        print(f"nota   {texto}")


def comparar(res, nombre, a, b, con_accion, diferencia_esperada=()):
    """Compares two manifests already in APIRETs (or both neutral), case by case."""
    ids = sorted(set(a) | set(b))
    for i in ids:
        if i not in a or i not in b:
            res.falla(f"{nombre}: {i} falta en {'el primero' if i not in a else 'el segundo'}")
            continue
        campos = [c for c in CAMPOS if c != "action"]
        abierto = a[i]["open"] == "0" or a[i]["open"] == "OK"
        if con_accion and abierto:
            campos.append("action")
        distintos = [c for c in campos if a[i][c] != b[i][c]]
        if not distintos:
            res.ok(f"{nombre}: {i}")
        elif i in diferencia_esperada:
            res.nota(f"{nombre}: {i} diferencia esperada (Spec H9, «H9b», «Probe and manifest», 5): "
                     + ", ".join(f"{c} {a[i][c]} / {b[i][c]}" for c in distintos))
        else:
            res.falla(f"{nombre}: {i}: " + ", ".join(f"{c} {a[i][c]} / {b[i][c]}" for c in distintos))


def esperadas(args):
    """The expected differences: case 5 only for a read-only run of H9b (--solo-lectura)."""
    return (EXPECTED_DIFFERENCE,) if args.solo_lectura else ()


def oraculo():
    a, oa, la, fa = leer_manifiesto(ORACULO / "H9B-A.TXT", "H9B")
    b, ob, lb, fb = leer_manifiesto(ORACULO / "H9B-B.TXT", "H9B")
    assert la == fa and lb == fb, "oráculo incompleto"
    assert not repetidos(oa + ob), f"oráculo con casos repetidos: {repetidos(oa + ob)}"
    a.update(b)
    return a


def completo(res, nombre, ruta, prefijo):
    casos, orden, lineas, fin = leer_manifiesto(ruta, prefijo)
    # One line per case (Spec H9, «H9b», «Probe and manifest»): a second line
    # of the same case would hide the first one in the dictionary (BUG-020).
    for i in repetidos(orden):
        res.falla(f"{nombre}: el caso {i} aparece {orden.count(i)} veces")
    if fin is None or fin != lineas:
        res.falla(f"{nombre}: {lineas} líneas {prefijo}, la línea fin dice {fin}")
    else:
        res.ok(f"{nombre}: {lineas} líneas, de inicio a fin")
    # 18 of case 1 (three files, six sizes), 1 of case 2, 2 of case 3 and 1 each of cases 4, 5 and 6.
    if len(casos) != 24:
        res.falla(f"{nombre}: {len(casos)} casos, se esperaban 24")
    return casos


def cmd_os2(args):
    res = Resultado()
    b = completo(res, "OS/2 B", args.com1, "H9B")
    comparar(res, "OS/2 B = oráculo", oraculo(), b, con_accion=True, diferencia_esperada=esperadas(args))
    return res.rc


def cmd_nativo(args):
    res = Resultado()
    n = completo(res, "nativo", args.com2, "H9BN")
    mapa = Mapa()
    comparar(res, "nativo tras el mapa = oráculo", oraculo(), {i: mapa.traducir(c) for i, c in n.items()},
             con_accion=True, diferencia_esperada=esperadas(args))
    return res.rc


def cmd_todos(args):
    res = Resultado()
    mapa = Mapa()
    os2 = completo(res, "OS/2 B", args.os2_b, "H9B")
    na = completo(res, "nativo A", args.nativo_a, "H9BN")
    nb = completo(res, "nativo B", args.nativo_b, "H9BN")
    comparar(res, "OS/2 B = oráculo", oraculo(), os2, con_accion=True, diferencia_esperada=esperadas(args))
    comparar(res, "nativo A = nativo B", na, nb, con_accion=True)
    for i in sorted(set(na) & set(nb)):
        if na[i]["action"] != nb[i]["action"]:
            res.falla(f"nativo A = nativo B: {i}: action {na[i]['action']} / {nb[i]['action']}")
    comparar(res, "nativo B tras el mapa = OS/2 B", {i: mapa.traducir(c) for i, c in nb.items()}, os2,
             con_accion=True)
    return res.rc


def mediana_p95(v):
    v = sorted(v)
    return statistics.median(v), v[min(len(v) - 1, (len(v) * 95 + 99) // 100 - 1)]


def cmd_medidas(args):
    texto = Path(args.com2).read_bytes().decode("latin-1")
    hz = re.search(r"^time: tsc hz=(\d+)", texto, re.M)
    series = {
        "files objref.open /disk": [int(x) for x in re.findall(r"^files: medida op=open ciclos=(\d+)", texto, re.M)],
        "files io.read /disk": [int(x) for x in re.findall(r"^files: medida op=read ciclos=(\d+)", texto, re.M)],
        "objects espera en objref.open /disk": [int(x) for x in re.findall(r"^objects: medida op=open espera_ciclos=(\d+)",
                                                                       texto, re.M)],
    }
    if not hz:
        print("medidas: falta la línea «time: tsc hz»")
        return 1
    f = int(hz.group(1))
    print(f"medidas: tsc hz={f}")
    for nombre, v in series.items():
        if not v:
            print(f"medidas: {nombre}: sin muestras")
            continue
        med, p95 = mediana_p95(v)
        print(f"medidas: {nombre}: muestras={len(v)} mediana={med:.0f} ciclos ({med * 1e6 / f:.1f} µs) "
              f"p95={p95} ciclos ({p95 * 1e6 / f:.1f} µs) min={min(v)} max={max(v)} distintos={len(set(v))}")
    return 0


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--solo-lectura", action="store_true",
                   help="case 5 is an expected difference (runs of H9b, before the read/write mode of H9c R3)")
    sub = p.add_subparsers(dest="orden", required=True)
    s = sub.add_parser("os2")
    s.add_argument("com1")
    s.set_defaults(f=cmd_os2)
    s = sub.add_parser("nativo")
    s.add_argument("com2")
    s.set_defaults(f=cmd_nativo)
    s = sub.add_parser("todos")
    s.add_argument("--os2-b", required=True)
    s.add_argument("--nativo-a", required=True)
    s.add_argument("--nativo-b", required=True)
    s.set_defaults(f=cmd_todos)
    s = sub.add_parser("medidas")
    s.add_argument("com2")
    s.set_defaults(f=cmd_medidas)
    args = p.parse_args()
    return args.f(args)


if __name__ == "__main__":
    sys.exit(main())
