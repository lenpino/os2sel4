#!/usr/bin/env python3
"""Keys and checks of the image h10k (Spec H10SH, section 7: Ctrl+C from the
keyboard during TYPE and at the question of DEL; test/h10k/README.md).

Usage:
  h10k.py teclas PORT COM1_LOG OUT_DIR
  h10k.py comprobar COM1_LOG COM2_LOG IMG [--comprobador PROG]

teclas plays PASOS by the VNC server of the VM on 127.0.0.1:PORT, which gives
the keys to the PS/2 keyboard of the VM. Each key goes after the text that it
answers is on COM1, never after a fixed time. A time limit only makes the run
fail. Leaves teclas.txt in OUT_DIR.

comprobar reads COM1 between two prompts and checks each command: the lines of
TYPE are a start of the file and not the whole of it, Ctrl+C gives the line
«H10SH: interrupted» and nothing else (Spec H10SH, 4.5), DEL deletes nothing
after Ctrl+C, and the next command answers. Then
COM2 (H10SH.EXE ended with EXIT and code 0), and the disk: E:\\CTRLC as the
host wrote it, except DOS, whose files the control case deletes with Y.

Exit codes: 0 when every check passed, 1 otherwise, 2 on a usage error.
"""

import argparse
import re
import struct
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h10  # noqa: E402
import h10t  # noqa: E402
import h9a_plantilla as h9a  # noqa: E402

CTRL_C = [0xFFE3, ord("c")]   # keysyms Control_L and c
PROMPT = r"\[[CE]:\\\]"
AVISO = "H10SH: interrupted\n"   # Spec H10SH, 4.5
PREGUNTA = r"\(Y/N\)\?"
MARCAS = (300, 8000)   # the lines of GRANDE.TXT that ask for Ctrl+C
TYPE = "TYPE CTRLC\\GRANDE.TXT"
DEL_UNO, DEL_DOS = "DEL CTRLC\\UNO\\*", "DEL CTRLC\\DOS\\*"
DIR_UNO, DIR_DOS = "DIR CTRLC\\UNO", "DIR CTRLC\\DOS"

# (text on COM1, searched after the one of the step before; keys).
PASOS = (
    (PROMPT, "E:<ret>"),
    (PROMPT, TYPE + "<ret>"),
    (rf"LINEA {MARCAS[0]:06d} ", "<ctrl-c>"),       # 1. Ctrl+C during TYPE
    (PROMPT, "VER<ret>"),
    (PROMPT, TYPE + "<ret>"),
    (rf"LINEA {MARCAS[1]:06d} ", "<ctrl-c>"),       # 2. again, later in the file
    (PROMPT, DEL_UNO + "<ret>"),
    (PREGUNTA, "<ctrl-c>"),                         # 3. Ctrl+C at the question
    (PROMPT, DIR_UNO + "<ret>"),
    (PROMPT, DEL_UNO + "<ret>"),
    (PREGUNTA, "Y"),                                # 4. Y without Enter, then Ctrl+C
    (r"Y", "<ctrl-c>"),
    (PROMPT, DIR_UNO + "<ret>"),
    (PROMPT, DEL_DOS + "<ret>"),
    (PREGUNTA, "Y<ret>"),                           # 5. the control: Y and Enter delete
    (PROMPT, DIR_DOS + "<ret>"),
    (PROMPT, "VER<ret>"),
    (PROMPT, "EXIT<ret>"),
)
LIMITE = 180   # s without the next text; it only makes the run fail


def leer(ruta):
    try:
        return Path(ruta).read_bytes().decode("latin-1")
    except FileNotFoundError:
        return ""


def tokens(texto):
    out = []
    for k, parte in enumerate(texto.split("<ctrl-c>")):
        if k:
            out.append(CTRL_C)
        out += h10.tokens(parte)
    return out


def tecla(s, combo):
    # The pace of the keyboard: 40 ms held, 40 ms after (as scripts/h10.py).
    for k in combo:
        s.sendall(struct.pack(">BBxxI", 4, 1, k))
    time.sleep(0.04)
    for k in reversed(combo):
        s.sendall(struct.pack(">BBxxI", 4, 0, k))
    time.sleep(0.04)


def cmd_teclas(args):
    from h8_vnc import conectar  # noqa: E402
    out = Path(args.salida)
    s = conectar("127.0.0.1", args.port)[0]
    pos, t0, ok = 0, time.time(), True
    with open(out / "teclas.txt", "w") as r:
        for n, (patron, teclas) in enumerate(PASOS, 1):
            rx, ultimo = re.compile(patron), time.time()
            while (m := rx.search(leer(args.com1), pos)) is None and time.time() - ultimo < LIMITE:
                time.sleep(0.02)
            if m is None:
                r.write(f"FALLA paso {n}: sin {patron!r} en {LIMITE} s después de {pos}\n")
                ok = False
                break
            pos = m.end()
            for combo in tokens(teclas):
                tecla(s, combo)
            r.write(f"{time.time() - t0:7.1f} s  paso {n}: {m.group(0)!r} en {m.start()}: {teclas!r}\n")
            r.flush()
    print(f"h10k teclas: {'ok' if ok else 'FALLA'} ({out / 'teclas.txt'})")
    return 0 if ok else 1


# --- Checks --------------------------------------------------------------------------------

def tramos(texto):
    """[(command, output)]: what COM1 has after each prompt, up to the next one."""
    out = []
    for t in re.split(PROMPT, texto.replace("\r", ""))[1:]:
        orden, _, salida = t.partition("\n")
        out.append((orden, salida))
    return out


def comprobar_type(res, nombre, marca, salida):
    todo = h10.grande().decode().replace("\r", "")
    # An interruption can leave a part of a line; the message follows, and nothing else.
    if not salida.endswith(AVISO):
        res.falla(f"{nombre}: la salida no termina en {AVISO!r}: {salida[-80:]!r}")
        return
    salida = salida[:-len(AVISO)]
    lineas = salida.count("\n")
    if not todo.startswith(salida):
        n = next((i for i, (a, b) in enumerate(zip(salida, todo)) if a != b), len(todo))
        res.falla(f"{nombre}: la salida no es un comienzo de GRANDE.TXT; difiere en {n}: {salida[n:n + 80]!r}")
    elif len(salida) == len(todo):
        res.falla(f"{nombre}: TYPE escribió el archivo entero; Ctrl+C no lo interrumpió")
    elif lineas < marca - 1:
        res.falla(f"{nombre}: {lineas} líneas, menos que la marca {marca}")
    else:
        res.ok(f"{nombre}: Ctrl+C tras la línea {marca} detuvo TYPE en {lineas} líneas de {h10.LINEAS}, con el aviso")


def comprobar_com1(res, texto):
    t = tramos(texto)
    esperados = ["E:", TYPE, "VER", TYPE, DEL_UNO, DIR_UNO, DEL_UNO, DIR_UNO, DEL_DOS, DIR_DOS, "VER", "EXIT"]
    vistos = [o for o, _ in t]
    if vistos != esperados:
        res.falla(f"COM1: comandos {vistos}, se esperaban {esperados}")
        return
    res.ok(f"COM1: {len(vistos)} comandos, cada uno en su prompt")
    s = [x for _, x in t]
    comprobar_type(res, "TYPE 1", MARCAS[0], s[1])
    comprobar_type(res, "TYPE 2", MARCAS[1], s[3])
    for n, i in ((1, 2), (2, 10)):
        (res.ok if re.fullmatch(r"H10SH 0\.2 [^\n]*\n", s[i]) else res.falla)(f"VER {n} responde: {s[i]!r}")
    for nombre, i, archivo, resto in (("Ctrl+C en la pregunta de DEL", 4, "UNO", "\n" + AVISO),
                                      ("Y sin Intro y Ctrl+C", 6, "UNO", "Y\n" + AVISO),
                                      ("control, Y e Intro", 8, "DOS", "Y\n")):
        espera = f"H10SH: delete all files of CTRLC\\{archivo}\\* (Y/N)?{resto}"
        (res.ok if s[i] == espera else res.falla)(f"{nombre}: {s[i]!r}")
    for nombre, i, n, b in (("DIR tras Ctrl+C", 5, 5, 35), ("DIR tras Y y Ctrl+C", 7, 5, 35),
                            ("DIR tras el control", 9, 0, 0)):
        fin = f"{n} file(s) {b} bytes, 2 dir(s)\n"
        (res.ok if s[i].endswith(fin) and s[i].count(".TXT\n") == n else res.falla)(
            f"{nombre}: {s[i].splitlines()[-1:]}, se espera {fin.strip()!r}")


def comprobar_imagen(res, ruta, comprobador):
    v = h9a.Volumen(Path(ruta).read_bytes())
    if comprobador:
        p = subprocess.run([comprobador, str(ruta)], capture_output=True, text=True, check=False)
        print("\n".join("       " + x for x in (p.stdout + p.stderr).strip().splitlines()))
        (res.ok if p.returncode == 0 else res.falla)(f"comprobador del anfitrión: rc={p.returncode}")
    (res.ok if v.fats_iguales else res.falla)("FAT1 igual a FAT2" if v.fats_iguales else "FAT1 distinta de FAT2")
    h10.contrastar_ctrlc(res, v, borrados=(h10.CTRLC_DIRS[1],))


def cmd_comprobar(args):
    res = h10t.Res()
    comprobar_com1(res, leer(args.com1))
    h10.contrastar_com2(res, leer(args.com2).replace("\r", ""))
    comprobar_imagen(res, args.img, args.comprobador)
    return res.rc


def main(argv):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    s = p.add_subparsers(dest="orden", required=True)
    t = s.add_parser("teclas")
    t.add_argument("port", type=int)
    t.add_argument("com1")
    t.add_argument("salida")
    c = s.add_parser("comprobar")
    c.add_argument("com1")
    c.add_argument("com2")
    c.add_argument("img")
    c.add_argument("--comprobador")
    args = p.parse_args(argv)
    return cmd_teclas(args) if args.orden == "teclas" else cmd_comprobar(args)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
