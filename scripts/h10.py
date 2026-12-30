#!/usr/bin/env python3
"""Disk, keys and checks of the image h10 (Spec H10, H10e, sections 3, 5 and
9, and the precisions of round e2; D-350; test/h10/imagen/README.md).

Usage:
  h10.py disco SALIDA
  h10.py teclas PORT COM2_LOG OUT_DIR
  h10.py enviar PORT TEXT
  h10.py com2 COM2_LOG
  h10.py cpio DIR
  h10.py imagen IMG --antes ANTES [--comprobador PROG] [--salida DIR]
  h10.py ctrlc IMG

disco builds, from the H9 template (test/fixtures/h9/plantilla, checked
against its SHA-256), the FAT16 disk of h10, which the image maps as E:. Its
root holds H10KID.EXE of R1, H10AUNO.EXE with its H10ADLL.DLL and
H10ADOS.EXE of H10a, PIPES.EXE of S0 and HOLA.TXT, a short text file. Every
binary is checked against its SHA-256 before it is written. The directory
CTRLC is for Ctrl+C from the keyboard (Spec H10SH, section 7), by hand in h10
and by VNC in h10k: GRANDE.TXT, a text of 4 MB with numbered lines, and the
directories UNO and DOS with five files each.

teclas plays test/h10/imagen/secuencia.txt by the VNC server of the VM on
127.0.0.1:PORT, synchronized by COM2 only: it starts at «os2: exec
H10SH.EXE»; after an external command it waits for «os2: execpgm» and «os2:
fin» of every child of H10SH.EXE (both children of a pipe); an internal
command leaves no line, so the external command that follows proves that
both were read; after EXIT it waits for «os2: fin» of H10SH.EXE. The pause
between keys is the pace of the keyboard. A time limit only makes the run
fail; it never gives the next step. It saves a capture of the screen after
the first external command and another after EXIT (no program reads them).
The keys go as on the US keyboard: Shift with the base key for upper case
letters and for > | : _ < and ".

enviar types TEXT and Enter by VNC, with no wait (the tests of the end of
the demonstration by hand).

com2 checks COM2 after the power-off: H10SH.EXE ended with code 0, and no
process started after that line.

cpio checks the SHA-256 of H10SH.EXE in the CPIO that the image packs
(D-350, 1).

imagen checks the disk after the run: the host checker of test/comprobador/,
FAT1 equal to FAT2, the files of the session (V.TXT, B.TXT, T.TXT, A.TXT and
P.TXT of E:\\) with the bytes of test/h10/imagen/esperado/, the files of the
disk unchanged against ANTES, CTRLC as disco wrote it, and no other entry in
the root.

ctrlc checks only CTRLC, after the demonstration by hand, which must not
change it.

Exit codes: 0 when every check passed, 1 otherwise, 2 on a usage error.
"""

import argparse
import hashlib
import re
import struct
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h9a_plantilla as h9a  # noqa: E402
import h10b  # noqa: E402
import h10t  # noqa: E402
from sparse_image import write_image  # noqa: E402

RAIZ = Path(__file__).resolve().parent.parent
PLANTILLA = RAIZ / "test/fixtures/h9/plantilla"
IMAGEN = RAIZ / "test/h10/imagen"
ESPERADO = IMAGEN / "esperado"
SECUENCIA = IMAGEN / "secuencia.txt"

# The binaries of the disk, with their SHA-256: H10KID.EXE of SHA256.TXT of
# R1; the others as in scripts/h10t.py.
DISCO = (
    ("H10KID.EXE", RAIZ / "out/s0/h10/H10KID.EXE",
     "3ff90202bdf5b1875551a4594a44ed4b74a8a5c302ed7b7e3024ec0e42f8a793"),
    ("H10AUNO.EXE", RAIZ / "out/s0/h10a/H10AUNO.EXE", h10t.SHA_PROPIOS["H10AUNO.EXE"]),
    ("H10ADLL.DLL", RAIZ / "out/s0/h10a/H10ADLL.DLL", h10t.SHA_PROPIOS["H10ADLL.DLL"]),
    ("H10ADOS.EXE", RAIZ / "out/s0/h10a/H10ADOS.EXE", h10t.SHA_PROPIOS["H10ADOS.EXE"]),
    ("PIPES.EXE", RAIZ / "out/s0/PIPES.EXE", h10t.SHA_PROPIOS["PIPES.EXE"]),
    ("HOLA.TXT", IMAGEN / "HOLA.TXT", None),
)
# The files that the session writes on E:\, in this order.
SESION = ("V.TXT", "B.TXT", "T.TXT", "A.TXT", "P.TXT")
H10SH_SHA = h10t.H10SH_SHA

# E:\CTRLC (Spec H10SH, section 7).
LINEAS = 65536   # of 64 bytes: 4 MB, so that a person has time to press Ctrl+C
CTRLC_DIRS = ("CTRLC\\UNO", "CTRLC\\DOS")

LIMITE = 120   # s; it only makes the run fail


def sha(b):
    return hashlib.sha256(b).hexdigest()


def grande(n=LINEAS):
    """The text of TYPE: n numbered lines of 64 bytes."""
    return b"".join(b"LINEA %06d %s\r\n" % (i, b"0123456789" * 4 + b"012345678") for i in range(1, n + 1))


def ctrlc_archivos():
    """{path: bytes} of the files of E:\\CTRLC."""
    out = {f"{d}\\F{k}.TXT": f"{d[-3:]} {k}\r\n".encode() for d in CTRLC_DIRS for k in range(5)}
    out["CTRLC\\GRANDE.TXT"] = grande()
    return out


def poner_ctrlc(d):
    d.directorio("", "CTRLC")
    for ruta in CTRLC_DIRS:
        d.directorio("CTRLC", ruta[-3:])
    for ruta, datos in ctrlc_archivos().items():
        padre, nombre = ruta.rsplit("\\", 1)
        d.archivo(padre, nombre, datos)


# --- Disk ----------------------------------------------------------------------------------

def disco(salida):
    img, esperado = h9a.leer_plantilla(PLANTILLA)
    if sha(img) != esperado:
        print("h10: la plantilla no tiene el SHA-256 registrado", file=sys.stderr)
        return 1
    d = h10b.Disco(bytearray(img))
    for nombre, ruta, h in DISCO:
        datos = ruta.read_bytes()
        if h is not None and sha(datos) != h:
            print(f"h10: {ruta} sha256={sha(datos)}, se esperaba {h}", file=sys.stderr)
            return 1
        d.archivo("", nombre, datos)
    poner_ctrlc(d)
    write_image(salida, d.img)
    print(f"h10: {salida} sha256={sha(d.img)}")
    return 0


# --- Keys ----------------------------------------------------------------------------------

KEYSYM = {"ret": 0xFF0D, "bs": 0xFF08, "shift": 0xFFE1}
# US keyboard: the character with Shift, and its base key.
SHIFT_US = {"*": "8", ">": ".", "<": ",", "|": "\\", ":": ";", "_": "-", '"': "'", "?": "/", "+": "=", "!": "1"}
BASE_US = set("abcdefghijklmnopqrstuvwxyz0123456789 .,\\;-'/=")


def tokens(texto):
    """The combinations of keys of texto: lists of keysyms held together."""
    out = []
    for m in re.finditer(r"<([a-z]+)>|(.)", texto, re.S):
        nombre, c = m.group(1), m.group(2)
        if nombre is not None:
            out.append([KEYSYM[nombre]])
        elif c in SHIFT_US:
            out.append([KEYSYM["shift"], ord(SHIFT_US[c])])
        elif c.isupper():
            out.append([KEYSYM["shift"], ord(c.lower())])
        elif c in BASE_US:
            out.append([ord(c)])
        else:
            raise ValueError(f"tecla sin traducción en el teclado de Estados Unidos: {c!r}")
    return out


class Vnc:
    """The RFB client of scripts/h8_vnc.py (security type None), on 127.0.0.1."""

    def __init__(self, port):
        from h8_vnc import conectar  # noqa: E402
        self.s = conectar("127.0.0.1", port)[0]

    def escribir(self, texto):
        # The pace of the keyboard: 40 ms held, 40 ms after (as scripts/h10c.py).
        for combo in tokens(texto + "<ret>"):
            for k in combo:
                self.s.sendall(struct.pack(">BBxxI", 4, 1, k))
            time.sleep(0.04)
            for k in reversed(combo):
                self.s.sendall(struct.pack(">BBxxI", 4, 0, k))
            time.sleep(0.04)


def secuencia(ruta=SECUENCIA):
    """[(children or "exit", keys)], checked: an internal command is followed by an external one."""
    pasos = []
    for linea in ruta.read_text().splitlines():
        if not linea.strip() or linea.startswith("#"):
            continue
        n, teclas = linea.split("\t", 1)
        pasos.append((n if n == "exit" else int(n), teclas))
    for (a, _), (b, t) in zip(pasos, pasos[1:]):
        if a == 0 and b == 0:
            raise ValueError(f"dos comandos internos seguidos, antes de «{t}»")
    if not pasos or pasos[-1][0] != "exit" or any(n == "exit" for n, _ in pasos[:-1]):
        raise ValueError("la secuencia debe terminar en EXIT, una sola vez")
    return pasos


RX_EXEC = re.compile(r"^os2: exec H10SH\.EXE pid=(\d+) ", re.M)
RX_EXECPGM = re.compile(r"^os2: execpgm \S+ pid=(\d+) padre=(\d+) ", re.M)
RX_FIN = re.compile(r"^os2: fin pid=(\d+) motivo=(\S+) codigo=(\d+)", re.M)


def com2(log):
    try:
        return Path(log).read_bytes().decode("latin-1").replace("\r", "")
    except FileNotFoundError:
        return ""


class Com2:
    def __init__(self, log):
        self.log = log

    def esperar(self, cond, limite=LIMITE):
        fin = time.time() + limite
        while time.time() < fin:
            r = cond(com2(self.log))
            if r:
                return r
            time.sleep(0.1)
        return None


def hijos(texto, sh):
    return [int(m.group(1)) for m in RX_EXECPGM.finditer(texto) if int(m.group(2)) == sh]


def terminados(texto):
    return {int(m.group(1)): (m.group(2), int(m.group(3))) for m in RX_FIN.finditer(texto)}


def cmd_teclas(args):
    port, log, out = int(args[0]), args[1], Path(args[2])
    out.mkdir(parents=True, exist_ok=True)
    pasos = secuencia()
    c = Com2(log)
    ok = True
    t0 = time.time()
    with open(out / "teclas.txt", "w") as r:
        def nota(m):
            r.write(f"{time.time() - t0:7.1f} s  {m}\n")
            r.flush()

        m = c.esperar(lambda t: RX_EXEC.search(t), 300)
        if m is None:
            nota("FALLA sin «os2: exec H10SH.EXE»")
            print(f"h10 teclas: FALLA ({out / 'teclas.txt'})")
            return 1
        sh = int(m.group(1))
        nota(f"ok inicio de H10SH.EXE, pid {sh}")
        k = Vnc(port)
        vistos = 0
        capturada = False
        for n, teclas in pasos:
            k.escribir(teclas)
            nota(f"teclas «{teclas}»")
            if n == 0:
                continue
            if n == "exit":
                f = c.esperar(lambda t: terminados(t).get(sh))
                if f is None:
                    nota(f"FALLA sin «os2: fin pid={sh}» de H10SH.EXE tras EXIT")
                    ok = False
                else:
                    nota(f"ok fin de H10SH.EXE: motivo={f[0]} codigo={f[1]}")
                break
            hs = c.esperar(lambda t: hijos(t, sh)[vistos:vistos + n] if len(hijos(t, sh)) >= vistos + n
                           else None)
            if hs is None:
                nota(f"FALLA sin los {n} inicios de hijos de H10SH.EXE")
                ok = False
                break
            fins = c.esperar(lambda t: all(h in terminados(t) for h in hs))
            if fins is None:
                nota(f"FALLA sin «os2: fin» de los hijos {hs}")
                ok = False
                break
            vistos += n
            t = terminados(com2(log))
            nota("ok hijos " + ", ".join(f"pid {h} codigo={t[h][1]}" for h in hs))
            if not capturada:
                captura(port, out / "pantalla-primer-externo.png", nota)
                capturada = True
        if ok:
            captura(port, out / "pantalla-tras-exit.png", nota)
    print(f"h10 teclas: {'ok' if ok else 'FALLA'} ({out / 'teclas.txt'})")
    return 0 if ok else 1


def captura(port, ruta, nota):
    p = subprocess.run([sys.executable, "-I", str(RAIZ / "scripts/h8_vnc.py"), "127.0.0.1", str(port),
                        "captura", str(ruta)], capture_output=True, text=True, check=False)
    nota(f"captura {ruta.name}: rc={p.returncode}")


def cmd_enviar(args):
    Vnc(int(args[0])).escribir(args[1])
    print(f"h10 enviar: «{args[1]}»")
    return 0


# --- Checks --------------------------------------------------------------------------------

def contrastar_com2(res, texto):
    m = RX_EXEC.search(texto)
    if m is None:
        res.falla("COM2: sin «os2: exec H10SH.EXE»")
        return
    sh = int(m.group(1))
    res.ok(f"COM2: {m.group(0).strip()}")
    fin = next((x for x in RX_FIN.finditer(texto) if int(x.group(1)) == sh), None)
    if fin is None:
        res.falla(f"COM2: sin «os2: fin pid={sh}» de H10SH.EXE")
        return
    (res.ok if fin.group(2) == "exit" and fin.group(3) == "0" else res.falla)(
        f"COM2: H10SH.EXE terminó: {fin.group(0)}")
    despues = [x for x in texto[fin.end():].splitlines() if re.match(r"os2: (exec|execpgm) ", x)]
    (res.falla if despues else res.ok)(
        "COM2: " + (f"un proceso empezó después del fin de H10SH.EXE: «{despues[0]}»" if despues
                    else "ningún proceso empezó después del fin de H10SH.EXE"))


def cmd_com2(args):
    res = h10t.Res()
    contrastar_com2(res, com2(args[0]))
    return res.rc


def cmd_cpio(args):
    res = h10t.Res()
    f = Path(args[0]) / "H10SH.EXE"
    visto = sha(f.read_bytes()) if f.exists() else "ausente"
    (res.ok if visto == H10SH_SHA else res.falla)(f"SHA-256 de H10SH.EXE en el CPIO: {visto}")
    return res.rc


def raiz(v):
    return sorted(n for _, n in h10t.entradas(v, 0) if n not in (".", ".."))


def contrastar_imagen(res, img, antes, comprobador=None, ruta=None, salida=None):
    res.nota(f"imagen {ruta}: sha256={sha(img)}")
    v = h9a.Volumen(img)
    if comprobador:
        p = subprocess.run([comprobador, str(ruta)], capture_output=True, text=True, check=False)
        print("\n".join("       " + x for x in (p.stdout + p.stderr).strip().splitlines()))
        (res.ok if p.returncode == 0 else res.falla)(f"comprobador del anfitrión: rc={p.returncode}")
    (res.ok if v.fats_iguales else res.falla)("FAT1 igual a FAT2" if v.fats_iguales else "FAT1 distinta de FAT2")
    va = h9a.Volumen(antes)
    for nombre in SESION:
        datos = h10t.leer_archivo(v, nombre)
        if datos is None:
            res.falla(f"imagen: no está E:\\{nombre}")
            continue
        if salida:
            (Path(salida) / nombre).write_bytes(datos)
        h10t.contrastar_texto(res, f"E:\\{nombre}", datos, (ESPERADO / nombre).read_bytes())
    for nombre in raiz(va):
        igual = h10t.leer_archivo(v, nombre) == h10t.leer_archivo(va, nombre)
        (res.ok if igual else res.falla)(f"imagen: E:\\{nombre} " + ("igual a antes de la corrida" if igual
                                                                    else "cambió o falta"))
    contrastar_ctrlc(res, v)
    otros = sorted(set(raiz(v)) - set(raiz(va)) - set(SESION))
    (res.falla if otros else res.ok)("imagen: " + (f"entradas no esperadas en E:\\: {', '.join(otros)}" if otros
                                                 else "ninguna otra entrada en E:\\"))


def contrastar_ctrlc(res, v, borrados=()):
    """The files of E:\\CTRLC as disco wrote them; those of the directories borrados are gone."""
    for d in ("CTRLC",) + CTRLC_DIRS:
        e = h10t.buscar(v, d)
        if e is None:
            res.falla(f"imagen: no está E:\\{d}")
            continue
        vistos = sorted(n for _, n in h10t.entradas(v, struct.unpack("<H", e[26:28])[0]) if n not in (".", ".."))
        hijos_de = sorted({r[len(d) + 1:].split("\\")[0] for r in ctrlc_archivos() if r.startswith(d + "\\")})
        esperados = [] if d in borrados else hijos_de
        (res.ok if vistos == esperados else res.falla)(f"imagen: E:\\{d} tiene {vistos} (se espera {esperados})")
    for ruta, datos in ctrlc_archivos().items():
        if ruta.rsplit("\\", 1)[0] in borrados:
            continue
        igual = h10t.leer_archivo(v, ruta) == datos
        (res.ok if igual else res.falla)(f"imagen: E:\\{ruta} " + ("con los bytes escritos por el anfitrión" if igual
                                                                  else "cambió o falta"))


def cmd_ctrlc(args):
    res = h10t.Res()
    contrastar_ctrlc(res, h9a.Volumen(Path(args[0]).read_bytes()))
    return res.rc


def cmd_imagen(args):
    res = h10t.Res()
    if args.salida:
        Path(args.salida).mkdir(parents=True, exist_ok=True)
    contrastar_imagen(res, Path(args.img).read_bytes(), Path(args.antes).read_bytes(), args.comprobador,
                      args.img, args.salida)
    return res.rc


def main(argv):
    if len(argv) == 2 and argv[0] == "disco":
        return disco(argv[1])
    if len(argv) == 4 and argv[0] == "teclas":
        return cmd_teclas(argv[1:])
    if len(argv) == 3 and argv[0] == "enviar":
        return cmd_enviar(argv[1:])
    if len(argv) == 2 and argv[0] == "com2":
        return cmd_com2(argv[1:])
    if len(argv) == 2 and argv[0] == "cpio":
        return cmd_cpio(argv[1:])
    if len(argv) == 2 and argv[0] == "ctrlc":
        return cmd_ctrlc(argv[1:])
    if argv and argv[0] == "imagen":
        p = argparse.ArgumentParser(prog="h10.py imagen")
        p.add_argument("img")
        p.add_argument("--antes", required=True)
        p.add_argument("--comprobador")
        p.add_argument("--salida")
        return cmd_imagen(p.parse_args(argv[1:]))
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
