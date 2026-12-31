#!/usr/bin/env python3
"""Disk and checks of the image h10t (Spec H10, H10e, sections 3 and 4;
D-350; test/h10t/README.md).

Usage:
  h10t.py disco SALIDA [--lleno]
  h10t.py s1 SH.TXT
  h10t.py transcripcion OBTENIDA ESPERADA
  h10t.py cb LINES
  h10t.py imagen IMG --arranque 1|2|3 --antes ANTES [--tras1 IMG1] [--comprobador PROG] [--salida DIR]

disco builds, from the H9 template (test/fixtures/h9/plantilla, checked
against its SHA-256), the FAT16 disk of h10t, which the image maps as C: and
as E: (as h10b). \\H10R1 holds what the sessions use: H10SH.EXE, H10KID.EXE,
B.TXT and SESION.TXT of R1, G1\\H10DA.DLL, F\\SUB\\H10KID.EXE, PIPES.EXE of S0,
S2.TXT, S3.TXT and S4.TXT, and LLENO\\, a subdirectory of one cluster whose 64
entries are taken. The root holds H10AUNO.EXE, its H10ADLL.DLL and
H10ADOS.EXE of H10a. Every binary is checked against its SHA-256 before it
is written. The entries that «DIR G1» lists get the dates seen in ArcaOS;
the others have the write date of D-325.

With --lleno it is the disk of boot 3, a full volume as H10VOL.EXE leaves it
in ArcaOS (Spec H10SH, 5 and 7): \\SUBF\\, one cluster with 62 empty files,
\\HOLGURA.TXT of 1100 bytes, and \\L000.DAT, which takes every cluster but one.
That one is for the transcript SH5.TXT, whose first line takes it, so no
cluster is free when the session runs its first command.

s1 contrasts the transcript of S1 with SH.TXT of R1 line by line. The only
differences allowed are E1, E2 and E3 of section 4, and the version that VER
writes (Spec H10SH, 7 and 8); any other fails.

transcripcion compares a transcript with its expected bytes (S2 to S5).

cb compares the cases of DosOpen with an initial size that H10T.EXE writes in
boot 3 with those of H10CB.EXE in ArcaOS (Spec H10SH, 5; CB1.TXT of R3): every
field but the free units, which H10T.EXE does not ask for. No other difference
is allowed.

imagen checks the disk after boot N: the host checker of test/comprobador/,
the SHA-256 of the binaries and of SESION.TXT read from the image, and the
files of the boot. Boot 1: SH.TXT (s1), SH2.TXT and SH4.TXT (transcripcion), the
bytes of E:\\ECO.TXT, no E:\\NOPIPE.TXT, and LLENO\\ grown by one cluster that
holds only NUEVO.TXT, with its first cluster equal to the one of ANTES (Spec
SG, 4.6; D-352, 9). Boot 2: SH3.TXT
(transcripcion), and SAL.TXT, KID.TXT and ECO.TXT with the expected bytes and
equal to those of IMG1. Boot 3: SH5.TXT (transcripcion), no free cluster,
SUBF\\ still of one cluster, with NUEVO.TXT, empty, only in the entry of the
deleted F000, HOLGURA.TXT grown inside its last cluster, and none of the names
that the session was refused or deleted. With --salida, the transcripts are copied there.
"""

import argparse
import hashlib
import re
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h9a_plantilla as h9a  # noqa: E402
import h10b  # noqa: E402
from sparse_image import write_image  # noqa: E402

RAIZ = Path(__file__).resolve().parent.parent
PLANTILLA = RAIZ / "test/fixtures/h9/plantilla"
T = RAIZ / "test/h10t"
ESPERADO = T / "esperado"
R1 = RAIZ / "docs/investigacion/h10/2026-12-17-r1/arcaos/salida"
ORACULO = R1 / "SH.TXT"

# SHA-256 of the files that are not in SHA256.TXT of R1: PIPES.EXE of S0
# (docs/investigacion/h7/2026-11-30-r4/os2sel4/sha256.txt) and the programs of
# H10a (out/s0/h10a/, built by scripts/s0-build.sh).
H10SH_SHA = "4734bb2f781521afb34067964ca00b44c559dbc84938ea269c3a91d892d8b3db"   # H10SH.EXE 0.2 (Spec H10SH, 6; D-355)
SHA_PROPIOS = {
    "PIPES.EXE": "d237a4af86f9ae2e477cb1585b9c4c67775284a8579bc83f90ebad3005ad3ee2",
    "H10AUNO.EXE": "8042208d5b4787cf86584f1857d15ec07fc2381b9248020496c6dc92bb188e2e",
    "H10ADLL.DLL": "28fd5fee8e7903bf36b041d81330972ba7305c8fc43178ea98c457d94c928851",
    "H10ADOS.EXE": "e9c33715e94e63fcf25de770e553c7ba31c7603319c862189dfd77ae7a309a67",
}
B_TXT = b"C:\\H10R1\\B.TXT"   # B.TXT of R1, 14 bytes, written there by H10DIR.EXE

# Date and time of the entries that «DIR G1» lists in SH.TXT of R1:
# 2026-12-17 20:25 («.»), 20:27 («..») and 19:27 (H10DA.DLL), seconds 0.
FECHA_R1 = ((2026 - 1980) << 9) | (12 << 5) | 17
HORA_PUNTO = (20 << 11) | (25 << 5)
HORA_PUNTOPUNTO = (20 << 11) | (27 << 5)
HORA_DLL = (19 << 11) | (27 << 5)

LLENO = "H10R1\\LLENO"
NUEVO = b"lleno\r\n"   # what S2 writes in LLENO\NUEVO.TXT


def sha(b):
    return hashlib.sha256(b).hexdigest()


def sha_r1():
    """{path with /: SHA-256} of SHA256.TXT of R1."""
    out = {}
    for linea in (R1 / "SHA256.TXT").read_text().splitlines():
        if linea.strip():
            h, nombre = linea.split()
            out[nombre] = h
    return out


def fuentes():
    """(parent, name, bytes) of every file of the disk, each checked."""
    r1 = sha_r1()
    lista = (
        ("H10R1", "H10SH.EXE", RAIZ / "out/guest/H10SH.EXE", H10SH_SHA),
        ("H10R1", "H10KID.EXE", RAIZ / "out/s0/h10/H10KID.EXE", r1["H10KID.EXE"]),
        ("H10R1", "SESION.TXT", R1 / "SESION.TXT", r1["SESION.TXT"]),
        ("H10R1", "PIPES.EXE", RAIZ / "out/s0/PIPES.EXE", SHA_PROPIOS["PIPES.EXE"]),
        ("H10R1\\G1", "H10DA.DLL", RAIZ / "out/s0/h10/g1/H10DA.DLL", r1["G1/H10DA.DLL"]),
        ("H10R1\\F\\SUB", "H10KID.EXE", RAIZ / "out/s0/h10/H10KID.EXE", r1["H10KID.EXE"]),
        ("", "H10AUNO.EXE", RAIZ / "out/s0/h10a/H10AUNO.EXE", SHA_PROPIOS["H10AUNO.EXE"]),
        ("", "H10ADLL.DLL", RAIZ / "out/s0/h10a/H10ADLL.DLL", SHA_PROPIOS["H10ADLL.DLL"]),
        ("", "H10ADOS.EXE", RAIZ / "out/s0/h10a/H10ADOS.EXE", SHA_PROPIOS["H10ADOS.EXE"]),
    )
    out = []
    for padre, nombre, ruta, esperado in lista:
        datos = ruta.read_bytes()
        if sha(datos) != esperado:
            raise SystemExit(f"h10t: {ruta} sha256={sha(datos)}, se esperaba {esperado}")
        out.append((padre, nombre, datos))
    b = (R1 / "B.TXT").read_bytes()
    if b != B_TXT:
        raise SystemExit("h10t: B.TXT de R1 no tiene el contenido esperado")
    out.append(("H10R1", "B.TXT", b))
    out.append(("H10R1", "S2.TXT", (T / "S2.TXT").read_bytes()))
    out.append(("H10R1", "S3.TXT", (T / "S3.TXT").read_bytes()))
    out.append(("H10R1", "S4.TXT", (T / "S4.TXT").read_bytes()))
    return out


def fechar(img, o, hora):
    img[o + 22:o + 24] = struct.pack("<H", hora)
    img[o + 24:o + 26] = struct.pack("<H", FECHA_R1)


def entrada_de(d, padre, nombre):
    """Offset of the entry nombre in the directory padre of the disk d."""
    n = h10b.nombre83(nombre) if nombre not in (".", "..") else nombre.encode().ljust(11)
    if d.dirs[padre] == 0:
        base, total = d.v.root * h9a.SECTOR, d.v.nroot
    else:
        base, total = d.v.lba_cluster(d.dirs[padre]) * h9a.SECTOR, d.tam // 32
    for i in range(total):
        if d.img[base + 32 * i:base + 32 * i + 11] == n:
            return base + 32 * i
    raise SystemExit(f"h10t: no está {padre}\\{nombre}")


HOLGURA = b"h" * 1100   # HOLGURA.TXT as H10VOL.EXE leaves it


def disco(salida, lleno):
    img, esperado = h9a.leer_plantilla(PLANTILLA)
    if sha(img) != esperado:
        print("h10t: la plantilla no tiene el SHA-256 registrado", file=sys.stderr)
        return 1
    archivos = fuentes()
    d = h10b.Disco(bytearray(img))
    if lleno:
        d.directorio("", "H10R1")
        d.archivo("H10R1", "H10SH.EXE", next(x for _, n, x in archivos if n == "H10SH.EXE"))
        d.archivo("H10R1", "S5.TXT", (T / "S5.TXT").read_bytes())
        d.archivo("", "HOLGURA.TXT", HOLGURA)
        d.directorio("", "SUBF")
        for k in range(d.tam // 32 - 2):
            d.archivo("SUBF", f"F{k:03d}", b"")
        d.archivo("", "L000.DAT", bytes((len(d.libres) - 1) * d.tam))
        write_image(salida, d.img)
        print(f"h10t: {salida} sha256={sha(d.img)} clusteres_libres={len(d.libres)}")
        return 0
    for padre, nombre in (("", "H10R1"), ("H10R1", "G1"), ("H10R1", "F"), ("H10R1\\F", "SUB"), ("H10R1", "LLENO")):
        d.directorio(padre, nombre)
    for padre, nombre, datos in archivos:
        d.archivo(padre, nombre, datos)
    # LLENO: «.», «..» and 62 empty files take its 64 entries.
    for k in range(d.tam // 32 - 2):
        d.archivo(LLENO, f"F{k:02d}.TXT", b"")
    fechar(d.img, entrada_de(d, "H10R1\\G1", "."), HORA_PUNTO)
    fechar(d.img, entrada_de(d, "H10R1\\G1", ".."), HORA_PUNTOPUNTO)
    fechar(d.img, entrada_de(d, "H10R1\\G1", "H10DA.DLL"), HORA_DLL)
    write_image(salida, d.img)
    print(f"h10t: {salida} sha256={sha(d.img)}")
    return 0


# --- Reading the image ---------------------------------------------------------------------

def entradas(v, cluster):
    """(raw entry, 8.3 name) of the directory that starts at cluster (0: the root)."""
    if cluster == 0:
        datos = v.img[v.root * h9a.SECTOR:(v.root + v.nroot_sec) * h9a.SECTOR]
    else:
        datos = v.leer(cluster, len(v.cadena(cluster)) * v.spc * h9a.SECTOR)
    for i in range(len(datos) // 32):
        e = datos[32 * i:32 * i + 32]
        if e[0] == 0:
            return
        if e[0] == 0xE5 or e[11] == 0x0F:
            continue
        base, ext = e[:8].decode("latin-1").rstrip(), e[8:11].decode("latin-1").rstrip()
        yield e, base + ("." + ext if ext else "")


def buscar(v, ruta):
    """The raw entry of ruta («DIR\\NAME»), or None."""
    cluster, e = 0, None
    for parte in ruta.split("\\"):
        e = next((x for x, n in entradas(v, cluster) if n == parte), None)
        if e is None:
            return None
        cluster = struct.unpack("<H", e[26:28])[0]
    return e


def leer_archivo(v, ruta):
    e = buscar(v, ruta)
    if e is None or e[11] & 0x10:
        return None
    c, size = struct.unpack("<H", e[26:28])[0], struct.unpack("<I", e[28:32])[0]
    return v.leer(c, size) if c else b""


def cluster_dir(v, ruta):
    e = buscar(v, ruta)
    c = struct.unpack("<H", e[26:28])[0]
    return v.img[v.lba_cluster(c) * h9a.SECTOR:(v.lba_cluster(c) + v.spc) * h9a.SECTOR]


# --- Contrasts -----------------------------------------------------------------------------

class Res:
    def __init__(self):
        self.rc = 0

    def ok(self, m):
        print(f"ok     {m}")

    def falla(self, m):
        print(f"FALLA  {m}")
        self.rc = 1

    def nota(self, m):
        print(f"       {m}")


def lineas(datos):
    """The lines of a transcript, without CR LF. A last fragment without CR LF is a line too."""
    t = datos.decode("latin-1").split("\r\n")
    if t and t[-1] == "":
        t.pop()
    return t


PIPE_S1 = "[C:\\H10R1]H10KID w sh.w 3000 | H10KID r sh.r"
DIR_SAL = "[C:\\H10R1]DIR E:\\SAL.TXT"
VER_S1 = "[C:\\H10R1]VER"
VER_01, VER_02 = "H10SH 0.1 (os2sel4 H10 R1), ", "H10SH 0.2 (os2sel4), "


def campos(linea, prefijo):
    """{field: value} of «S0 H10KID.<case> field=value»."""
    resto = linea[len(prefijo):]
    k, _, val = resto.partition("=")
    return k, val


def contrastar_s1(res, obtenido, oraculo=None):
    a = lineas(oraculo if oraculo is not None else ORACULO.read_bytes())
    b = lineas(obtenido)
    if not obtenido.endswith(b"\r\n"):
        res.falla("S1: la transcripción no termina en CR LF")
    if any("\n" in x or "\r" in x for x in b):
        res.falla("S1: hay un fin de línea distinto de CR LF")
    ia = ib = 0
    while ia < len(a) and ib < len(b):
        la, lb = a[ia], b[ib]
        if la == DIR_SAL and lb == DIR_SAL and ia + 1 < len(a) and ib + 1 < len(b):
            # E1: the date and time of E:\SAL.TXT; name and size equal (D-325).
            esperada = "1980-01-01 00:00" + a[ia + 1][16:]
            if b[ib + 1] == esperada:
                res.ok(f"S1 E1: «{b[ib + 1]}» (ArcaOS «{a[ia + 1]}»)")
            else:
                res.falla(f"S1 E1: línea {ib + 2}: «{b[ib + 1]}», se esperaba «{esperada}»")
            ia, ib = ia + 2, ib + 2
            continue
        if la == VER_S1 and lb == VER_S1 and ia + 1 < len(a) and ib + 1 < len(b):
            # The interpreter of the session is 0.2; the version of OS/2 is equal.
            esperada = a[ia + 1].replace(VER_01, VER_02, 1)
            if b[ib + 1] == esperada:
                res.ok(f"S1 VER: «{b[ib + 1]}» (ArcaOS «{a[ia + 1]}»)")
            else:
                res.falla(f"S1 VER: línea {ib + 2}: «{b[ib + 1]}», se esperaba «{esperada}»")
            ia, ib = ia + 2, ib + 2
            continue
        if la == PIPE_S1 and lb == PIPE_S1:
            ra, rb = [], []
            ia, ib = ia + 1, ib + 1
            while ia < len(a) and a[ia].startswith("S0 H10KID.sh."):
                ra.append(a[ia])
                ia += 1
            while ib < len(b) and b[ib].startswith("S0 H10KID.sh."):
                rb.append(b[ib])
                ib += 1
            contrastar_pipe(res, ra, rb, ib)
            continue
        if la != lb:
            res.falla(f"S1: línea {ib + 1}: «{lb}», ArcaOS línea {ia + 1}: «{la}»")
        ia, ib = ia + 1, ib + 1
    if ia < len(a):
        res.falla(f"S1: faltan {len(a) - ia} líneas desde la {ia + 1} de ArcaOS: «{a[ia]}»")
    if ib < len(b):
        res.falla(f"S1: sobran {len(b) - ib} líneas desde la {ib + 1}: «{b[ib]}»")
    if res.rc == 0:
        res.ok(f"S1: {len(b)} líneas, iguales a SH.TXT de R1 salvo VER, E1, E2 y E3")


def contrastar_pipe(res, ra, rb, fin):
    """E2 and E3 on the lines of «sh.w | sh.r»."""
    wa = [x for x in ra if x.startswith("S0 H10KID.sh.w ")]
    wb = [x for x in rb if x.startswith("S0 H10KID.sh.w ")]
    pa = [x for x in ra if x.startswith("S0 H10KID.sh.r ")]
    pb = [x for x in rb if x.startswith("S0 H10KID.sh.r ")]
    otras = [x for x in rb if x not in wb and x not in pb]
    if otras:
        res.falla(f"S1 E2: líneas ajenas a sh.w y sh.r antes de la línea {fin + 1}: {otras}")
    if wb == wa:
        res.ok(f"S1 E2: sh.w, {len(wb)} líneas en su orden, iguales a ArcaOS")
    else:
        res.falla(f"S1 E2: sh.w {wb}, ArcaOS {wa}")
    ka = [campos(x, "S0 H10KID.sh.r ") for x in pa]
    kb = [campos(x, "S0 H10KID.sh.r ") for x in pb]
    if [k for k, _ in kb] != [k for k, _ in ka]:
        res.falla(f"S1 E2: los campos de sh.r o su orden difieren: {[k for k, _ in kb]}")
        return
    va, vb = dict(ka), dict(kb)
    for k in ("reader_bytes", "reader_last_rc", "reader_last_pcb"):
        (res.ok if vb[k] == va[k] else res.falla)(f"S1 E3: sh.r {k}={vb[k]} (ArcaOS {va[k]})")
    try:
        lecturas, maximo = int(vb["reader_reads"]), int(vb["reader_max"])
    except ValueError:
        res.falla(f"S1 E3: reader_reads={vb['reader_reads']} reader_max={vb['reader_max']} no son números")
        return
    (res.ok if lecturas >= 2 else res.falla)(f"S1 E3: sh.r reader_reads={lecturas} (al menos 2; ArcaOS "
                                             f"{va['reader_reads']})")
    (res.ok if 1 <= maximo <= 3000 else res.falla)(f"S1 E3: sh.r reader_max={maximo} (de 1 a 3000; ArcaOS "
                                                   f"{va['reader_max']})")


def contrastar_texto(res, nombre, obtenido, esperado):
    if obtenido == esperado:
        res.ok(f"{nombre}: {len(lineas(obtenido))} líneas, {len(obtenido)} bytes, iguales a lo esperado")
        return
    a, b = lineas(esperado), lineas(obtenido)
    for i in range(max(len(a), len(b))):
        la = a[i] if i < len(a) else "(no hay)"
        lb = b[i] if i < len(b) else "(no hay)"
        if la != lb:
            res.falla(f"{nombre}: línea {i + 1}: «{lb}», se esperaba «{la}»")
            return
    res.falla(f"{nombre}: {len(obtenido)} bytes, se esperaban {len(esperado)}; las líneas coinciden "
              f"(difieren los fines de línea)")


# --- Commands ------------------------------------------------------------------------------

def cmd_s1(args):
    res = Res()
    contrastar_s1(res, Path(args.obtenido).read_bytes())
    return res.rc


def cmd_transcripcion(args):
    res = Res()
    contrastar_texto(res, Path(args.obtenido).name, Path(args.obtenido).read_bytes(),
                     Path(args.esperada).read_bytes())
    return res.rc


CB_ARCAOS = RAIZ / "docs/investigacion/h10sh/2026-12-30-r3/arcaos/salida/CB1.TXT"


def cb_cases(text, probe):
    """The lines of the cases s.<size> and r.<size> of a probe, without its name and the free units."""
    lines = re.findall(rf"^S0 {probe}\.([sr]\.[0-9]+ .*?)\r?$", text, re.M)
    return [x for x in lines if not x.split(" ")[1].startswith("free_")]


def cmd_cb(args):
    res = Res()
    expected = cb_cases(CB_ARCAOS.read_text(encoding="latin-1"), "H10CB")
    got = cb_cases(Path(args.lines).read_text(encoding="latin-1"), "H10T")
    for i in range(max(len(expected), len(got))):
        a, b = (x[i] if i < len(x) else "(no hay)" for x in (got, expected))
        (res.ok if a == b else res.falla)(f"cbFile: «{a}»" + ("" if a == b else f", ArcaOS da «{b}»"))
    return res.rc


def imagen_llena(res, v, antes):
    """What S5 left on the full volume."""
    def ver(bien, m):
        (res.ok if bien else res.falla)(f"imagen: {m}")

    libres = [sum(x.entrada(c) == 0 for c in range(2, x.clusters + 2)) for x in (antes, v)]
    ver(libres == [1, 0], f"clústeres libres antes y después: {libres} (se espera [1, 0])")
    n = len(v.cadena(struct.unpack("<H", buscar(v, "SUBF")[26:28])[0]))
    ver(n == 1, f"E:\\SUBF tiene {n} clústeres (se espera 1)")
    a, b = cluster_dir(antes, "SUBF"), cluster_dir(v, "SUBF")
    cambian = [i for i in range(len(a) // 32) if a[32 * i:32 * i + 32] != b[32 * i:32 * i + 32]]
    e = buscar(v, "SUBF\\NUEVO.TXT")
    ver(cambian == [2] and e is not None and e == b[64:96] and e[26:32] == bytes(6),
        f"E:\\SUBF: cambian las entradas {cambian} (se espera la 2, NUEVO.TXT vacío)")
    ver(leer_archivo(v, "HOLGURA.TXT") == HOLGURA + b"tres\r\n", "E:\\HOLGURA.TXT creció dentro de su último clúster")
    ver(leer_archivo(v, "L000.DAT") == leer_archivo(antes, "L000.DAT"), "E:\\L000.DAT igual a antes de la corrida")
    hay = [x for x in ("RAIZD", "S5A.TXT", "S5B.TXT", "SUBF\\SUB", "CB.TXT", "SUBF\\CB.TXT") if buscar(v, x) is not None]
    ver(not hay, f"no quedan nombres rechazados o eliminados: {hay}")


def cmd_imagen(args):
    res = Res()
    img = Path(args.img).read_bytes()
    res.nota(f"imagen {args.img}: sha256={sha(img)}")
    v = h9a.Volumen(img)
    if args.comprobador:
        p = subprocess.run([args.comprobador, args.img], capture_output=True, text=True, check=False)
        salida = (p.stdout + p.stderr).strip()
        print("\n".join("       " + x for x in salida.splitlines()))
        (res.ok if p.returncode == 0 else res.falla)(f"comprobador del anfitrión: rc={p.returncode}")
    (res.ok if v.fats_iguales else res.falla)("FAT1 igual a FAT2" if v.fats_iguales else "FAT1 distinta de FAT2")
    r1 = dict(sha_r1(), **{"H10SH.EXE": H10SH_SHA})
    for ruta, clave in (("H10R1\\H10SH.EXE", "H10SH.EXE"), ("H10R1\\H10KID.EXE", "H10KID.EXE"),
                        ("H10R1\\F\\SUB\\H10KID.EXE", "H10KID.EXE"), ("H10R1\\G1\\H10DA.DLL", "G1/H10DA.DLL"),
                        ("H10R1\\SESION.TXT", "SESION.TXT"))[:1 if args.arranque == 3 else None]:
        datos = leer_archivo(v, ruta)
        h = sha(datos) if datos is not None else "(no está)"
        (res.ok if h == r1[clave] else res.falla)(f"imagen: {ruta} sha256={h} (se espera {r1[clave][:8]}…)")
    salida = Path(args.salida) if args.salida else None
    if salida:
        salida.mkdir(parents=True, exist_ok=True)

    def transcripcion(ruta):
        datos = leer_archivo(v, ruta)
        if datos is None:
            res.falla(f"imagen: no está {ruta}")
            return None
        if salida:
            (salida / ruta.split("\\")[-1]).write_bytes(datos)
        return datos

    if args.arranque == 1:
        datos = transcripcion("H10R1\\SH.TXT")
        if datos is not None:
            contrastar_s1(res, datos)
        datos = transcripcion("H10R1\\SH2.TXT")
        if datos is not None:
            contrastar_texto(res, "SH2.TXT", datos, (ESPERADO / "SH2.TXT").read_bytes())
        datos = transcripcion("H10R1\\SH4.TXT")
        if datos is not None:
            contrastar_texto(res, "SH4.TXT", datos, (ESPERADO / "SH4.TXT").read_bytes())
        eco = leer_archivo(v, "ECO.TXT")
        if eco is None:
            res.falla("imagen: no está E:\\ECO.TXT")
        else:
            contrastar_texto(res, "ECO.TXT", eco, (ESPERADO / "ECO.TXT").read_bytes())
        hay = buscar(v, "NOPIPE.TXT") is not None
        (res.falla if hay else res.ok)(f"imagen: E:\\NOPIPE.TXT {'existe' if hay else 'no existe'}")
        nuevo = leer_archivo(v, f"{LLENO}\\NUEVO.TXT")
        (res.ok if nuevo == NUEVO else res.falla)(f"imagen: E:\\{LLENO}\\NUEVO.TXT={nuevo}, se espera {NUEVO}")
        cadena = v.cadena(struct.unpack("<H", buscar(v, LLENO)[26:28])[0])
        segundo = [n for _, n in entradas(v, cadena[1])] if len(cadena) == 2 else None
        (res.ok if segundo == ["NUEVO.TXT"] else res.falla)(f"imagen: E:\\{LLENO} tiene {len(cadena)} clústeres "
                                                            f"(se esperan 2); entradas del segundo: {segundo}")
        antes = h9a.Volumen(Path(args.antes).read_bytes())
        igual = cluster_dir(v, LLENO) == cluster_dir(antes, LLENO)
        (res.ok if igual else res.falla)(f"imagen: el primer clúster de E:\\{LLENO} "
                                         + ("es igual al de antes del arranque" if igual else "cambió"))
    elif args.arranque == 3:
        datos = transcripcion("H10R1\\SH5.TXT")
        if datos is not None:
            contrastar_texto(res, "SH5.TXT", datos, (ESPERADO / "SH5.TXT").read_bytes())
        antes = h9a.Volumen(Path(args.antes).read_bytes())
        imagen_llena(res, v, antes)
    else:
        datos = transcripcion("H10R1\\SH3.TXT")
        if datos is not None:
            contrastar_texto(res, "SH3.TXT", datos, (ESPERADO / "SH3.TXT").read_bytes())
        tras1 = h9a.Volumen(Path(args.tras1).read_bytes()) if args.tras1 else None
        for nombre in ("SAL.TXT", "KID.TXT", "ECO.TXT"):
            datos = leer_archivo(v, nombre)
            if datos is None:
                res.falla(f"imagen: no está E:\\{nombre}")
                continue
            contrastar_texto(res, f"E:\\{nombre}", datos, (ESPERADO / nombre).read_bytes())
            if tras1 is not None:
                igual = leer_archivo(tras1, nombre) == datos
                (res.ok if igual else res.falla)(f"imagen: E:\\{nombre} igual tras el arranque 1 y el 2"
                                                 if igual else f"imagen: E:\\{nombre} cambió entre arranques")
    return res.rc


def main(argv):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    s = p.add_subparsers(dest="orden", required=True)
    d = s.add_parser("disco")
    d.add_argument("salida")
    d.add_argument("--lleno", action="store_true")
    a = s.add_parser("s1")
    a.add_argument("obtenido")
    t = s.add_parser("transcripcion")
    t.add_argument("obtenido")
    t.add_argument("esperada")
    c = s.add_parser("cb")
    c.add_argument("lines")
    i = s.add_parser("imagen")
    i.add_argument("img")
    i.add_argument("--arranque", type=int, choices=(1, 2, 3), required=True)
    i.add_argument("--antes", required=True)
    i.add_argument("--tras1")
    i.add_argument("--comprobador")
    i.add_argument("--salida")
    args = p.parse_args(argv[1:])
    if args.orden == "disco":
        return disco(args.salida, args.lleno)
    return {"s1": cmd_s1, "cb": cmd_cb, "transcripcion": cmd_transcripcion, "imagen": cmd_imagen}[args.orden](args)


if __name__ == "__main__":
    sys.exit(main(sys.argv))
