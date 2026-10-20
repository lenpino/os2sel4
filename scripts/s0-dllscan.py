#!/usr/bin/env python3
"""DLLSCAN of Spec S0 (group E; D-148, D-162): aggregated summary of the LX
metadata of a directory of DLLs (copies of \\OS2\\DLL\\*.DLL and \\OS2\\*.DLL
that S0.CMD E leaves in $S0_SHARED/S0/DLLSCAN/; never versioned).

Usage: s0-dllscan.py <dir>
       s0-dllscan.py --ordinales <DLL>
           Spec S0, R7b (D-178): the ordinals of one DLL (DOSCALL1.DLL of
           ArcaOS) by entry type, as ranges, and the names that some of them
           have. It confirms that an ordinal taken from the import libraries
           of the Toolkit 4.5 exists and is a 32-bit entry (03h).
       s0-dllscan.py --exportaciones <DLL> [--solo <list>]
           Spec S0, R7b (D-178): the exports of one DLL (DOSCALLS.DLL of
           ArcaOS): ordinal, name, name table (resident or non-resident) and
           entry type of every ordinal with a name. With --solo, only the
           APIs of the list (one name per line, # for comments; a name
           DosXxx also matches the export DOS32XXX, case-insensitively), and
           a line «falta» for each requested name without an export.

Only the format metadata is read (D-162): the MZ stub pointer, the LX
header, the object table and the entry table; never the pages. Sources in
docs/fuentes.md: «Formato LX para S6a» (header fields §2.2, entry bundles
00h-04h and 80h §2.8), «LX: indicadores de módulo» (00000004h per-process
initialization, 40000000h per-process termination, EIP OBJECT # = 0 without
entry routine) and «LX: indicador de objeto» (0020h shared, 2000h Big).

The output is aggregated: counts per category, without module names.
«entradas_tipo_XXh» counts entries and «modulos_con_entradas_tipo_XXh» the
modules with at least one entry bundle of type XXh (entry table, §2.8; page
types are never read); «ordinales_saltados_00h» and
«modulos_con_ordinales_saltados_00h» count the ordinals skipped by bundles
of type 00h and the modules that have them.
"""

import struct
import sys
from collections import Counter
from pathlib import Path

INIT_POR_PROCESO = 0x00000004
TERM_POR_PROCESO = 0x40000000
OBJ_COMPARTIDO = 0x0020
OBJ_BIG = 0x2000
TAM_BUNDLE = {1: 3, 2: 5, 3: 5, 4: 7}   # bytes per entry after the bundle header (§2.8)


class NoLX(Exception):
    pass


def leer(datos):
    """Metadata of one module: flags, EIP object, objects and entry bundles."""
    if len(datos) < 0x40 or datos[:2] != b"MZ":
        raise NoLX("sin MZ")
    lx = struct.unpack_from("<I", datos, 0x3C)[0]
    if datos[lx:lx + 2] != b"LX":
        raise NoLX(datos[lx:lx + 2].decode("latin-1") or "?")
    flags, = struct.unpack_from("<I", datos, lx + 0x10)
    eip_obj, = struct.unpack_from("<I", datos, lx + 0x18)
    obj_off, nobj = struct.unpack_from("<II", datos, lx + 0x40)
    ent_off, = struct.unpack_from("<I", datos, lx + 0x5C)
    objetos = [struct.unpack_from("<I", datos, lx + obj_off + 24 * i + 8)[0] for i in range(nobj)]
    bundles = []   # (type without 80h, parameter typing, object, count)
    p = lx + ent_off
    while p < len(datos) and datos[p] != 0:
        cnt, tipo = datos[p], datos[p + 1]
        base = tipo & 0x7F
        if base == 0:
            bundles.append((0, False, 0, cnt))
            p += 2
            continue
        if base not in TAM_BUNDLE:
            raise NoLX(f"bundle {tipo:02X}h")
        obj, = struct.unpack_from("<H", datos, p + 2)
        bundles.append((base, bool(tipo & 0x80), obj, cnt))
        p += 4 + cnt * TAM_BUNDLE[base]
    return flags, eip_obj, objetos, bundles


def nombres(datos, off, fin=None):
    """(name, ordinal) of a name table (LX §2.7): LEN, name, ORDINAL; LEN 0 ends."""
    salida = []
    p = off
    while p < len(datos) and (fin is None or p < fin) and datos[p] != 0:
        n = datos[p]
        nombre = datos[p + 1:p + 1 + n].decode("latin-1")
        ordinal, = struct.unpack_from("<H", datos, p + 1 + n)
        salida.append((nombre, ordinal))
        p += 3 + n
    return salida


def exportaciones(datos):
    """[(ordinal, name, table, type, object)] of the exports with a name;
    the first resident name (the module, ordinal 0) is left out."""
    if len(datos) < 0x40 or datos[:2] != b"MZ":
        raise NoLX("sin MZ")
    lx = struct.unpack_from("<I", datos, 0x3C)[0]
    if datos[lx:lx + 2] != b"LX":
        raise NoLX("no es LX")
    _, _, _, bundles = leer(datos)
    tipo = {}
    o = 1
    for base, _, obj, cnt in bundles:
        for k in range(cnt):
            if base:
                tipo[o + k] = (base, obj)
        o += cnt
    res_off, = struct.unpack_from("<I", datos, lx + 0x58)
    nores_off, nores_tam = struct.unpack_from("<II", datos, lx + 0x88)
    filas = [(o, n, "residente") for n, o in nombres(datos, lx + res_off)[1:]]
    if nores_off and nores_tam:
        filas += [(o, n, "no_residente") for n, o in nombres(datos, nores_off, nores_off + nores_tam)[1:]]
    return sorted((o, n, t, *tipo.get(o, (None, None))) for o, n, t in filas)


def rangos(numeros):
    """«a-b,c,d-e» of a sorted list of integers."""
    partes = []
    for n in numeros:
        if partes and partes[-1][1] == n - 1:
            partes[-1][1] = n
        else:
            partes.append([n, n])
    return ",".join(f"{a}-{b}" if a != b else f"{a}" for a, b in partes)


def listar_ordinales(ruta):
    datos = Path(ruta).read_bytes()
    _, _, _, bundles = leer(datos)
    por_tipo = {}
    o = 1
    for base, _, _, cnt in bundles:
        if base:
            por_tipo.setdefault(base, []).extend(range(o, o + cnt))
        o += cnt
    print(f"# DLLSCAN (Spec S0, R7b): ordinales de {Path(ruta).name} por tipo de entrada, solo metadatos LX (D-162)")
    print(f"ultimo_ordinal={o - 1}")
    for base in sorted(por_tipo):
        print(f"tipo={base:02X}h cantidad={len(por_tipo[base])} ordinales={rangos(por_tipo[base])}")
    for ordinal, nombre, tabla, tipo, _ in exportaciones(datos):
        t = f"{tipo:02X}h" if tipo is not None else "sin_entrada"
        print(f"nombre ordinal={ordinal} tipo={t} tabla={tabla} nombre={nombre}")


def clave(nombre):
    """Name for matching: upper case; DOS32XXX and DOSXXX are the same API."""
    n = nombre.upper()
    return "DOS" + n[5:] if n.startswith("DOS32") else n


def listar_exportaciones(ruta, solo=None):
    filas = exportaciones(Path(ruta).read_bytes())
    print(f"# DLLSCAN (Spec S0, R7b): exportaciones de {Path(ruta).name}, solo metadatos LX (D-162)")
    pedidos = None
    if solo:
        pedidos = [l.split("#", 1)[0].strip() for l in Path(solo).read_text().splitlines()]
        pedidos = [p for p in pedidos if p]
        indice = {clave(p): p for p in pedidos}
        filas = [f for f in filas if clave(f[1]) in indice]
    for o, n, t, tp, obj in filas:
        tipo = f"{tp:02X}h obj={obj}" if tp is not None else "sin_entrada"
        extra = f" pedido={indice[clave(n)]}" if pedidos else ""
        print(f"ordinal={o} nombre={n} tabla={t} tipo={tipo}{extra}")
    if pedidos:
        hay = {clave(f[1]) for f in filas}
        for p in pedidos:
            if clave(p) not in hay:
                print(f"falta={p}")


def resumir(directorio):
    c = Counter()
    for ruta in sorted(Path(directorio).iterdir()):
        if ruta.suffix.upper() != ".DLL" or not ruta.is_file():
            continue
        c["archivos"] += 1
        try:
            flags, eip_obj, objetos, bundles = leer(ruta.read_bytes())
        except (NoLX, struct.error, IndexError) as e:
            c[f"no_lx {e}" if isinstance(e, NoLX) else "no_lx truncado"] += 1
            continue
        c["lx"] += 1
        if eip_obj == 0:
            c["sin_rutina_de_entrada"] += 1
        else:
            c["init_por_proceso" if flags & INIT_POR_PROCESO else "init_global"] += 1
            c["term_por_proceso" if flags & TERM_POR_PROCESO else "term_global"] += 1
        compartidos = sum(1 for f in objetos if f & OBJ_COMPARTIDO)
        if compartidos:
            c["modulos_con_objeto_compartido"] += 1
            c["objetos_compartidos"] += compartidos
        c["objetos"] += len(objetos)
        tipos = set()
        for base, tipado, obj, cnt in bundles:
            tipos.add(base)
            c["ordinales_saltados_00h" if base == 0 else f"entradas_tipo_{base:02X}h"] += cnt
            if tipado:
                c["bundles_con_tipado_80h"] += 1
            if base == 1 and 1 <= obj <= len(objetos) and objetos[obj - 1] & OBJ_BIG:
                c["entradas_01h_en_objeto_de_32_bits"] += cnt
        # Modules with at least one entry bundle of each type (entry types of
        # LX §2.8, not page types); type 00h only skips ordinals.
        for t in tipos:
            c["modulos_con_ordinales_saltados_00h" if t == 0 else f"modulos_con_entradas_tipo_{t:02X}h"] += 1
        if 4 in tipos:
            c["modulos_con_forwarders"] += 1
    return c


def main(argv):
    if argv and argv[0] == "--ordinales":
        if len(argv) != 2:
            print("uso: s0-dllscan.py --ordinales <DLL>", file=sys.stderr)
            return 2
        try:
            listar_ordinales(argv[1])
        except (NoLX, OSError, struct.error, IndexError) as e:
            print(f"s0-dllscan: {argv[1]}: {e}", file=sys.stderr)
            return 2
        return 0
    if argv and argv[0] == "--exportaciones":
        if len(argv) not in (2, 4) or (len(argv) == 4 and argv[2] != "--solo"):
            print("uso: s0-dllscan.py --exportaciones <DLL> [--solo <lista>]", file=sys.stderr)
            return 2
        try:
            listar_exportaciones(argv[1], argv[3] if len(argv) == 4 else None)
        except (NoLX, OSError, struct.error, IndexError) as e:
            print(f"s0-dllscan: {argv[1]}: {e}", file=sys.stderr)
            return 2
        return 0
    if len(argv) != 1 or not Path(argv[0]).is_dir():
        print("uso: s0-dllscan.py <directorio>", file=sys.stderr)
        return 2
    c = resumir(argv[0])
    print("# DLLSCAN (Spec S0, grupo E): resumen agregado de metadatos LX (D-162)")
    for k in sorted(c):
        print(f"{k}={c[k]}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
