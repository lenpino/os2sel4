#!/usr/bin/env python3
"""Keys and checks of the images h10c and h10cn (Spec H10, H10c; D-347, 9;
test/h10c/README.md, test/h10cn/README.md).

Usage:
  h10c.py teclas h10c|h10cn qmp SOCKET LOG OUT_DIR
  h10c.py teclas h10c|h10cn vnc PORT LOG OUT_DIR
  h10c.py comprobar h10c COM1_LOG OUT_DIR
  h10c.py comprobar h10cn COM1_LOG COM2_LOG OUT_DIR
  h10c.py teclas h10dn qmp|vnc SOCKET|PORT COM2_LOG OUT_DIR
  h10c.py comprobar h10dn COM1_LOG COM2_LOG OUT_DIR

The image h10dn (Spec H10, H10d, d2, part 1c; test/h10dn/README.md) uses
the same keys: its markers «H10DN <case> wait=1» are on COM2, and
comprobar h10dn checks the lines «H10DN ...» of the client and of the
personality on COM2 against ESPERADO_D and the echo on COM1.

teclas follows LOG, where the image writes its markers (COM1 for h10c,
COM2 for h10cn): for each step it waits for the marker of the case after
the previous one, and then sends the keys of that case, by QMP send-key in
A or by VNC on 127.0.0.1:PORT in B. Keys go one at a time. Leaves
teclas.txt in OUT_DIR and exits with 0 if every marker came and every key
was sent.

comprobar h10c reads the lines «S0 <probe>.<case> <field>=<value>» of COM1
and checks every expected value of ESPERADO (H10C.EXE), the echo, the
contrast of H10LEE.EXE with the output of ArcaOS (LEE.TXT of R1) and the
session of H10SH.EXE. comprobar h10cn checks the lines «H10CN <case> ...»
of COM2 against ESPERADO_N and the echo on COM1. Each leaves
comprobacion.txt in OUT_DIR and exits with 0 if all match.
"""

import json
import os
import re
import socket
import struct
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LEE_TXT = ROOT / "docs/investigacion/h10/2026-12-17-r1/arcaos/salida/LEE.TXT"

# --- Keys --------------------------------------------------------------------------------

# A key is a token: a printable character, or <name> (ret, bs, tab, esc,
# up, left, f1, f3, ctrl-<letter>). Upper case letters go with Shift.
TOKEN = re.compile(r"<([a-z0-9-]+)>|(.)", re.S)
QCODE = {"ret": "ret", "bs": "backspace", "tab": "tab", "esc": "esc", "up": "up", "left": "left",
         "f1": "f1", "f3": "f3", " ": "spc"}
KEYSYM = {"ret": 0xFF0D, "bs": 0xFF08, "tab": 0xFF09, "esc": 0xFF1B, "up": 0xFF52, "left": 0xFF51,
          "f1": 0xFFBE, "f3": 0xFFC0, "shift": 0xFFE1, "ctrl": 0xFFE3}


def tokens(texto):
    """Each key of texto as a list of names of keys held together."""
    out = []
    for m in TOKEN.finditer(texto):
        nombre, c = m.group(1), m.group(2)
        if nombre is not None:
            if nombre.startswith("ctrl-"):
                out.append(["ctrl", nombre[5:]])
            else:
                out.append([nombre])
        elif c == " ":
            out.append([" "])
        elif c.isupper():
            out.append(["shift", c.lower()])
        elif c.isalnum():
            out.append([c])
        else:
            raise ValueError(f"tecla sin traducción: {c!r}")
    return out


class Qmp:
    def __init__(self, path, timeout=30):
        fin = time.time() + timeout
        while True:
            try:
                self.s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                self.s.connect(path)
                break
            except OSError:
                self.s.close()
                if time.time() > fin:
                    raise
                time.sleep(0.2)
        self.f = self.s.makefile("rwb")
        self._leer()
        self.cmd("qmp_capabilities")

    def _leer(self):
        while True:
            linea = self.f.readline()
            if not linea:
                raise RuntimeError("QMP cerrado")
            msg = json.loads(linea)
            if "event" not in msg:
                return msg

    def cmd(self, nombre, **args):
        pedido = {"execute": nombre}
        if args:
            pedido["arguments"] = args
        self.f.write(json.dumps(pedido).encode() + b"\n")
        self.f.flush()
        r = self._leer()
        if "error" in r:
            raise RuntimeError(f"{nombre}: {r['error']}")
        return r.get("return")

    def tecla(self, combo):
        codigos = [QCODE.get(k, k) for k in combo]
        self.cmd("send-key", keys=[{"type": "qcode", "data": c} for c in codigos], **{"hold-time": 30})
        time.sleep(0.03)


class Vnc:
    """The RFB client of scripts/h8_vnc.py (security type None)."""

    def __init__(self, port):
        sys.path.insert(0, str(ROOT / "scripts"))
        from h8_vnc import conectar  # noqa: E402
        self.s = conectar("127.0.0.1", port)[0]

    def tecla(self, combo):
        syms = [KEYSYM[k] if k in KEYSYM else ord(k) for k in combo]
        for k in syms:
            self.s.sendall(struct.pack(">BBxxI", 4, 1, k))
        time.sleep(0.04)
        for k in reversed(syms):
            self.s.sendall(struct.pack(">BBxxI", 4, 0, k))
        time.sleep(0.04)


# --- Steps -------------------------------------------------------------------------------

A437 = "a" * 437

# (marker, keys, pause in s before the keys). The marker is a regular
# expression over COM1, searched after the previous one; keys None: none.
def mark(probe, case, field="cb"):
    return rf"S0 {probe}\.{re.escape(case)} {field}=\d+\r?\n"


PASOS = [
    (mark("H10C", "r1.abc"), "abc<ret>", 0),
    (mark("H10C", "r2.backspace"), "abcX<bs>d<ret>", 0),
    (mark("H10C", "r3.esc"), "abc<esc>xy<ret>", 0),
    (mark("H10C", "r4.ctrlz"), "<ctrl-z><ret>", 0),
    (mark("H10C", "r4.after"), "q<ret>", 0),
    (mark("H10C", "r5.empty"), "<ret>", 0),
    (mark("H10C", "r6.tab"), "a<tab>b<ret>", 0),
    (mark("H10C", "r7.short"), "abcdefgh<ret>", 0),
    (mark("H10C", "r8.zero"), "z<ret>", 0),
    (mark("H10C", "r9.exact"), "abcd<ret>", 0),
    (mark("H10C", "r9.next"), "y<ret>", 0),
    (mark("H10C", "r10.split_cr"), "ab<ret>", 0),
    (mark("H10C", "z1.abc_ctrlz"), "abc<ctrl-z><ret>", 0),
    (mark("H10C", "z2.abc_ctrlz_def"), "abc<ctrl-z>def<ret>", 0),
    (mark("H10C", "z3.two_bytes"), "abc<ctrl-z><ret>", 0),
    (mark("H10C", "z3.after"), "<ret>", 0),
    (mark("H10C", "c1.controls"), "A<ctrl-a><ctrl-c><up><left><f1><f3><ret>", 0),
    (mark("H10C", "c2.backspace_ctrl"), "x<ctrl-a><bs>y<ret>", 0),
    (mark("H10C", "c3.tab_row_edge"), "a" * 79 + "<tab><bs>b<ret>", 0),
    (mark("H10C", "l1.436"), "a" * 436 + "<ret>", 0),
    (mark("H10C", "l2.437"), A437 + "<ret>", 0),
    (mark("H10C", "l3.438"), A437 + "b<ret>", 0),
    (mark("H10C", "l4.limit_backspace"), A437 + "b<bs>c<ret>", 0),
    (mark("H10C", "l5.limit_controls"), "<ctrl-a>" * 200 + "a" * 300 + "<ret>", 0),
    (mark("H10C", "a1.two_threads", "wait"), "uno<ret>dos<ret>", 0.6),
    (mark("H10C", "a2.read_then_key", "wait"), "ab<ret>k", 0.8),
    (mark("H10C", "a3.key_then_read", "wait"), "qxy<ret>", 0.6),
    (r"H10C OUTPUT DURING THE READ\r?\n", "fin<ret>", 0.2),
    (mark("H10CK", "child_edit"), "xyz", 0.2),
    (mark("H10C", "o1.after"), "ok<ret>", 0),
    (mark("H10CK", "child_read"), "abc", 0.2),
    (mark("H10C", "o2.after"), "ok<ret>", 0),
    (mark("H10CK", "child_partial"), "abcdef<ret>", 0),
    (mark("H10C", "h1.read_handle1"), "uno<ret>", 0),
    (mark("H10C", "h2.read_handle2"), "dos<ret>", 0),
    (mark("H10C", "h3.read_dup"), "dup<ret>", 0),
    (mark("H10C", "i3.console_again"), "fin<ret>", 0),
    # H10LEE.EXE, the keys of R1 (docs/investigacion/h10/2026-12-17-r1/README.md,
    # section 5): for d8 the promoter typed z and Enter, so d9 came at once.
    (mark("H10LEE", "d1.abc"), "abc<ret>", 0),
    (mark("H10LEE", "d2.retroceso"), "abcX<bs>d<ret>", 0),
    (mark("H10LEE", "d3.esc"), "abc<esc>xy<ret>", 0),
    (mark("H10LEE", "d4.ctrlz"), "<ctrl-z><ret>", 0),
    (mark("H10LEE", "d5.vacia"), "<ret>", 0),
    (mark("H10LEE", "d6.tab"), "a<tab>b<ret>", 0),
    (mark("H10LEE", "d7.corto"), "abcdefgh<ret>", 0),
    (mark("H10LEE", "d8.cero"), "z<ret>", 0),
    (mark("H10LEE", "d9.siguiente"), "z<ret>", 0),
    # d10: Ctrl+C is the character 0x03 until H10d (D-310; D-347, 8).
    (mark("H10LEE", "d10.ctrlc"), "<ctrl-c><ret>", 0),
    # H10SH.EXE: its prompt is [X:\dir] (guest/h10sh/README.md).
    (r"\[C:\\\]", "echo hola<ret>", 0.3),
    (r"hola\r?\n(?:.*\n)*?\[C:\\\]", "ver<ret>", 0.3),
    (r"ver\r?\n(?:.*\n)*?\[C:\\\]", "exit<ret>", 0.3),
]


# The native reader h10cnc: markers «H10CN <case> cb=<n>» on COM2.
def mark_n(case):
    return rf"H10CN {re.escape(case)} cb=\d+\r?\n"


PASOS_N = [
    (mark_n("n1.message"), "abc<ret>", 0),
    (mark_n("n2.window"), "x" * 300 + "<ret>", 0),
    (mark_n("n3.short"), "abcdefgh<ret>", 0),
    (mark_n("n4.zero"), "z<ret>", 0),
    (mark_n("n5.ctrlz"), "abc<ctrl-z>def<ret>", 0),
    (mark_n("n6.limit"), "a" * 438 + "<ret>", 0),
]

# The native image h10dn (Spec H10, H10d, d2, part 1c): markers
# «H10DN <case> wait=1» on COM2. Each Ctrl+C is one step of the personality.
def mark_d(case):
    return rf"H10DN {re.escape(case)} wait=1\r?\n"


PASOS_D = [
    (mark_d("p1.console"), "<ctrl-c>", 0),
    (mark_d("p2.pipes"), "<ctrl-c>", 0),
    (mark_d("p3.time"), "<ctrl-c>", 0),
    (mark_d("p4.console"), "<ctrl-c>ok<ret>", 0),
    (mark_d("p5.pipes"), "<ctrl-c>", 0),
    (mark_d("p6.console"), "<ctrl-c><ret>", 0),
]
PASOS_POR_IMAGEN = {"h10c": PASOS, "h10cn": PASOS_N, "h10dn": PASOS_D}
FIN = {"h10c": r"S0 H10C\.fin ok=1", "h10cn": r"H10CN fin", "h10dn": r"H10DN (OK|FALLA)"}


def com1(log):
    try:
        return Path(log).read_bytes().decode("latin-1")
    except FileNotFoundError:
        return ""


def esperar(log, patron, desde, timeout):
    fin = time.time() + timeout
    rx = re.compile(patron)
    while time.time() < fin:
        m = rx.search(com1(log), desde)
        if m:
            return m
        time.sleep(0.1)
    return None


def teclas(args):
    imagen, modo, destino, log, out = args
    pasos = PASOS_POR_IMAGEN[imagen]
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    k = Qmp(destino) if modo == "qmp" else Vnc(int(destino))
    pos, ok = 0, True
    with open(out / "teclas.txt", "w") as r:
        for patron, texto, pausa in pasos:
            m = esperar(log, patron, pos, 120)
            if m is None:
                r.write(f"FALLA sin marca {patron!r} después de {pos}\n")
                ok = False
                break
            pos = m.end()
            time.sleep(0.15 + pausa)
            combos = tokens(texto)
            for c in combos:
                k.tecla(c)
            r.write(f"ok marca {patron!r} teclas={len(combos)}\n")
            r.flush()
        if ok and esperar(log, FIN[imagen], pos, 120) is None:
            r.write(f"FALLA sin {FIN[imagen]!r}\n")
            ok = False
    print(f"h10c teclas: {'ok' if ok else 'FALLA'} ({out / 'teclas.txt'})")
    return 0 if ok else 1


# --- Expected values ---------------------------------------------------------------------

def hx(b):
    return " ".join(f"{x:02X}" for x in b)


def leido(b, rc=0):
    return {"rc": str(rc), "pcb": str(len(b)), "bytes": f'"{hx(b)}"'}


CRLF = b"\r\n"
ESPERADO = {
    "r1.abc": leido(b"abc" + CRLF),
    "r2.backspace": leido(b"abcd" + CRLF),
    "r3.esc": leido(b"xy" + CRLF),
    "r4.ctrlz": leido(b""),
    "r4.after": leido(b"q" + CRLF),
    "r5.empty": leido(CRLF),
    "r6.tab": leido(b"a\tb" + CRLF),
    "r7.short": leido(b"abcd"),
    "r7.next": leido(b"efgh" + CRLF),
    "r8.zero": leido(b""),
    "r8.next": leido(b"z" + CRLF),
    "r9.exact": leido(b"abcd" + CRLF),
    "r9.next": leido(b"y" + CRLF),
    "r10.split_cr": leido(b"ab\r"),
    "r10.lf": leido(b"\n"),
    "z1.abc_ctrlz": leido(b"abc"),
    "z2.abc_ctrlz_def": leido(b"abc"),
    "z3.two_bytes": leido(b"ab"),
    "z3.rest": leido(b"c"),
    "z3.after": leido(CRLF),
    "c1.controls": leido(b"A\x01\x03" + CRLF),
    "c2.backspace_ctrl": leido(b"xy" + CRLF),
    "c3.tab_row_edge": leido(b"a" * 79 + b"b" + CRLF),
    "l1.436": leido(b"a" * 436 + CRLF),
    "l2.437": leido(b"a" * 437 + CRLF),
    "l3.438": leido(b"a" * 437 + CRLF),
    "l4.limit_backspace": leido(b"a" * 436 + b"c" + CRLF),
    "l5.limit_controls": leido(b"\x01" * 200 + b"a" * 237 + CRLF),
    "a1.thread2": leido(b"uno" + CRLF),
    "a1.thread1": leido(b"dos" + CRLF),
    "a2.read": leido(b"ab" + CRLF),
    "a2.key": {"rc": "0"},
    "a3.key": {"rc": "0"},
    "a3.read": leido(b"xy" + CRLF),
    "a4.write": {"rc": "0"},
    "a4.read": leido(b"fin" + CRLF),
    "o1.child_edit": {"exec_rc": "0"},
    "o1.after": leido(b"ok" + CRLF),
    "o2.child_read": {"exec_rc": "0", "kill_rc": "0", "wait_rc": "0"},
    "o2.after": leido(b"ok" + CRLF),
    "o3.child_partial": {"exec_rc": "0"},
    "o3.rest": leido(b"cdef" + CRLF),
    "h1.read_handle1": leido(b"uno" + CRLF),
    "h2.read_handle2": leido(b"dos" + CRLF),
    "h3.dup": {"rc": "0", "fhstate_rc": "0", "fhstate": "0x00080042", "write_rc": "0"},
    "h3.read_dup": leido(b"dup" + CRLF),
    "h4.file": {"create_rc": "0"},
    "h4.file_read": {"open_rc": "0", "write_rc": "5", **leido(b"line of the file" + CRLF)},
    "h5.file_write": {"open_rc": "0", "write_rc": "0", "rc": "5"},
    "h6.pipe": {"create_rc": "0", "write_on_read_end_rc": "5", "write_rc": "0"},
    "h6.read_on_write_end": {"rc": "5"},
    "h6.read": leido(b"line of the file" + CRLF),
    "i.save": {"rc": "0"},
    "i1.file": {"create_rc": "0", "open_rc": "0", "dup_rc": "0"},
    "i1.read": leido(b"ab\x08c\x1b\x1a\x01\r\nxyz"),
    "i1.end": leido(b""),
    "i2.pipe": {"create_rc": "0", "write_rc": "0", "dup_rc": "0"},
    "i2.read": leido(b"ab\x08c\x1b\x1a\x01\r\nxyz"),
    "i2.end": leido(b""),
    "i.restore": {"rc": "0"},
    "i3.console_again": leido(b"fin" + CRLF),
    "lee": {"exec_rc": "0", "code_terminate": "0x00000000", "code_result": "0x00000000"},
    "sh": {"exec_rc": "0", "code_terminate": "0x00000000"},
    "fin": {"ok": "1"},
}
# The KBDKEYINFO of the key reads: chChar at offset 2 and chScan at 4
# (KKI_CHAR and KKI_SCAN of guest/h6/text32.h).
TECLA = {"a2.key": (0x6B, 0x25), "a3.key": (0x71, 0x10)}
# The three handles of the console give the word observed in ArcaOS.
FHSTATE = "0x00080042"
# The child of o1 must not return from its read; the one of o2 must not either.
NO_DEBE = [("H10CK", "child_edit", "returned"), ("H10CK", "child_read", "rc")]
# H10LEE: the fields that differ from ArcaOS by nature (time, CPU, the
# expected difference of d10 under D-310).
LEE_IGNORADOS = {"ms"}
LEE_DIFERENCIA_D10 = {"d10.ctrlc": {"rc": "0", "pcb": "0x00000003", "bytes": '"03 0D 0A"'}}
# Not anchored: the echo of a line dropped at the end of a process has no
# CR LF, so the next line of the probe follows it on the same line.
RE_LINEA = re.compile(r"S0 (\w+)\.(\S+) (\w+)=(.*?)\r?$", re.M)


def valores(texto, probe):
    """{case: [(field, value), ...]} of the probe, in order. The fields of
    128 bytes of a long read («b000», «b128», ...) are joined into «bytes»."""
    d = {}
    for p, caso, campo, valor in RE_LINEA.findall(texto):
        if p == probe:
            d.setdefault(caso, []).append((campo, valor))
    for caso, campos in d.items():
        trozos = [v.strip('"') for c, v in campos if re.fullmatch(r"b\d{3}", c)]
        if trozos:
            campos[:] = [(c, v) for c, v in campos if not re.fullmatch(r"b\d{3}", c)]
            campos.append(("bytes", '"' + " ".join(trozos) + '"'))
    return d


def leido_n(b):
    return f'st=OK n={len(b)} bytes="{hx(b)}"'


ESPERADO_N = {
    "n1.message": leido_n(b"abc" + CRLF),
    "n2.window": leido_n(b"x" * 300 + CRLF),
    "n3.short": leido_n(b"abc"),
    "n3.next": leido_n(b"defgh" + CRLF),
    "n4.zero": leido_n(b""),
    "n4.next": leido_n(b"z" + CRLF),
    "n5.ctrlz": leido_n(b"abc"),
    "n6.limit": leido_n(b"a" * 437 + CRLF),
}


def comprobar_n(args):
    log1, log2, out = args
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    texto, eco = com1(log2), com1(log1)
    lineas, fallas = [], 0
    for caso, esperado in ESPERADO_N.items():
        m = re.search(rf"^H10CN {re.escape(caso)} (st=\S+ n=\d+ bytes=\"[^\"]*\") after=(\S+)\r?$", texto, re.M)
        visto = m.group(1) if m else None
        ok = visto == esperado and m.group(2) == "0xee"
        lineas.append(("ok    " if ok else "FALLA ") + f"H10CN {caso} {visto} after={m.group(2) if m else None}"
                      + ("" if ok else f" esperado {esperado} after=0xee"))
        fallas += 0 if ok else 1
    for que, patron in (("fin", r"^H10CN fin\r?$"), ("OK de la personalidad", r"^H10CN OK [AB]\r?$")):
        ok = re.search(patron, texto, re.M) is not None
        lineas.append(("ok    " if ok else "FALLA ") + que)
        fallas += 0 if ok else 1
    for e, que in (("abc\r\n", "eco de n1"), ("abc^Zdef\r\n", "eco de Ctrl+Z")):
        ok = e in eco
        lineas.append(("ok    " if ok else "FALLA ") + f"COM1: {que} {e!r}")
        fallas += 0 if ok else 1
    with open(out / "comprobacion.txt", "w") as f:
        f.write("\n".join(lineas) + "\n")
        f.write(f"h10cn: {len(lineas) - fallas} de {len(lineas)} ok, {fallas} fallas\n")
    print(f"h10cn comprobar: {len(lineas) - fallas} de {len(lineas)} ok, {fallas} fallas ({out / 'comprobacion.txt'})")
    return 0 if fallas == 0 else 1


def leido_d(st, b=b""):
    return f'st={st} n={len(b)} bytes="{hx(b)}"'


# The client h10dnc: INTERRUPTED in each server after its raise; after the
# clears, a read and a wait that finish normally; without subscriber, Ctrl+C
# is the key 0x03 again (D-310).
ESPERADO_D = {
    "p1.console": leido_d("INTERRUPTED"),
    "p2.pipes": leido_d("INTERRUPTED"),
    "p3.time": leido_d("INTERRUPTED"),
    "p4.console": leido_d("OK", b"ok" + CRLF),
    "p4.time": leido_d("OK"),
    "p5.pipes": leido_d("OK", b"x"),
    "p6.console": leido_d("OK", b"\x03" + CRLF),
}
# The personality h10dnper, in this order: «H10DN per.<step> <call> st=<status>».
PERSONALIDAD_D = [
    "per.0 break_subscribe.1 st=OK",
    "per.take st=OK count=1 session=0",
    "per.1 raise.console st=OK",
    "per.take st=OK count=1 session=0",
    "per.2 raise.pipes st=OK",
    "per.2 clear.console st=OK",
    "per.take st=OK count=1 session=0",
    "per.3 raise.time st=OK",
    "per.3 clear.pipes st=OK",
    "per.take st=OK count=1 session=0",
    "per.4 clear.time st=OK",
    "per.take st=OK count=1 session=0",
    "per.5 break_subscribe.0 st=OK",
    "per.5 writer st=OK",
]


def comprobar_d(args):
    log1, log2, out = args
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    texto, eco = com1(log2), com1(log1)
    lineas, fallas = [], 0

    def anotar(ok, msg):
        nonlocal fallas
        lineas.append(("ok    " if ok else "FALLA ") + msg)
        fallas += 0 if ok else 1

    for caso, esperado in ESPERADO_D.items():
        m = re.search(rf"^H10DN {re.escape(caso)} (st=\S+ n=\d+ bytes=\"[^\"]*\")\r?$", texto, re.M)
        visto = m.group(1) if m else None
        anotar(visto == esperado, f"H10DN {caso} {visto}" + ("" if visto == esperado else f" esperado {esperado}"))
    per = [m.group(1) for m in re.finditer(r"^H10DN (per\.\S+ .*?)\r?$", texto, re.M)]
    anotar(per == PERSONALIDAD_D, f"personalidad: {len(per)} líneas, en el orden esperado"
           if per == PERSONALIDAD_D else f"personalidad: {per} esperado {PERSONALIDAD_D}")
    for que, patron in (("fin", r"^H10DN fin\r?$"), ("OK de la personalidad", r"^H10DN OK [AB]\r?$")):
        anotar(re.search(patron, texto, re.M) is not None, que)
    anotar(re.search(r"^H10DN FALLA", texto, re.M) is None, "ninguna línea «H10DN FALLA»")
    # Only the Ctrl+C of p6 enters the keyboard queue and is echoed.
    anotar("ok\r\n" in eco, "COM1: eco de p4 'ok\\r\\n'")
    anotar(eco.count("^C") == 1 and "^C\r\n" in eco, f"COM1: un solo eco de Ctrl+C, el de p6 (vistos {eco.count('^C')})")
    with open(out / "comprobacion.txt", "w") as f:
        f.write("\n".join(lineas) + "\n")
        f.write(f"h10dn: {len(lineas) - fallas} de {len(lineas)} ok, {fallas} fallas\n")
    print(f"h10dn comprobar: {len(lineas) - fallas} de {len(lineas)} ok, {fallas} fallas ({out / 'comprobacion.txt'})")
    return 0 if fallas == 0 else 1


def comprobar(args):
    log, out = args
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    texto = com1(log)
    h = valores(texto, "H10C")
    lineas, fallas = [], 0

    def anotar(ok, msg):
        nonlocal fallas
        lineas.append(("ok    " if ok else "FALLA ") + msg)
        fallas += 0 if ok else 1

    for caso, campos in ESPERADO.items():
        visto = dict(h.get(caso, []))
        for campo, valor in campos.items():
            anotar(visto.get(campo) == valor, f"H10C.{caso} {campo}={visto.get(campo)} esperado={valor}")
    for caso, (ch, scan) in TECLA.items():
        info = dict(h.get(caso, [])).get("info", '""').strip('"').split()
        ok = len(info) >= 5 and int(info[2], 16) == ch and int(info[4], 16) == scan
        anotar(ok, f"H10C.{caso} info={' '.join(info[:6])} chChar=0x{ch:02X} chScan=0x{scan:02X}")
    fh = [v for c, v in h.get("h.fhstate", []) if c == "mode"]
    anotar(fh == [FHSTATE] * 3, f"H10C.h.fhstate mode={fh} esperado={FHSTATE} x3")
    k = valores(texto, "H10CK")
    for probe, caso, campo in NO_DEBE:
        anotar(campo not in dict(k.get(caso, [])), f"{probe}.{caso} sin {campo}")
    # The echo, in order, on COM1 (D-347, 1; provisional rules).
    for eco, que in (("abcX\b \bd\r\n", "Retroceso"), ("abc\\\r\nxy\r\n", "Esc"), ("^Z\r\n", "Ctrl+Z"),
                     ("a       b\r\n", "Tab"), ("A^A^C\r\n", "^X sin flechas ni F1/F3"),
                     ("x^A\b \b\b \by\r\n", "Retroceso sobre ^A"),
                     ("H10C OUTPUT DURING THE READ\r\n", "salida durante la lectura")):
        anotar(eco in texto, f"eco de {que}: {eco!r}")
    # H10LEE against ArcaOS.
    arca = valores(LEE_TXT.read_text(encoding="latin-1"), "H10LEE")
    lee = valores(texto, "H10LEE")
    for caso, campos in arca.items():
        if caso == "cabecera":
            continue
        propio = dict(lee.get(caso, []))
        for campo, valor in campos:
            if campo in LEE_IGNORADOS:
                continue
            esperado = LEE_DIFERENCIA_D10.get(caso, {}).get(campo, valor)
            clase = "diferencia esperada (D-310) " if caso in LEE_DIFERENCIA_D10 else ""
            anotar(propio.get(campo) == esperado,
                   f"H10LEE.{caso} {campo}={propio.get(campo)} {clase}ArcaOS={valor}")
    for caso, campos in LEE_DIFERENCIA_D10.items():
        propio = dict(lee.get(caso, []))
        for campo, valor in campos.items():
            if campo not in dict(arca.get(caso, [])):
                anotar(propio.get(campo) == valor, f"H10LEE.{caso} {campo}={propio.get(campo)} "
                                                   f"diferencia esperada (D-310), sin valor en ArcaOS")
    anotar("fin" in lee and dict(lee["fin"]).get("ok") == "1", "H10LEE.fin ok=1")
    # H10SH reads its commands with DosRead: the echo of the keys and the output of ECHO.
    anotar(re.search(r"\[C:\\\]echo hola\r\nhola\r\n", texto) is not None, "H10SH: echo hola")
    anotar(re.search(r"\[C:\\\]ver\r\n", texto) is not None, "H10SH: ver")
    anotar(re.search(r"\[C:\\\]exit\r\n", texto) is not None, "H10SH: exit")
    with open(out / "comprobacion.txt", "w") as f:
        f.write("\n".join(lineas) + "\n")
        f.write(f"h10c: {len(lineas) - fallas} de {len(lineas)} ok, {fallas} fallas\n")
    print(f"h10c comprobar: {len(lineas) - fallas} de {len(lineas)} ok, {fallas} fallas ({out / 'comprobacion.txt'})")
    return 0 if fallas == 0 else 1


def main():
    a = sys.argv[1:]
    if len(a) == 6 and a[0] == "teclas" and a[1] in ("h10c", "h10cn", "h10dn") and a[2] in ("qmp", "vnc"):
        return teclas(a[1:])
    if len(a) == 4 and a[0] == "comprobar" and a[1] == "h10c":
        return comprobar(a[2:])
    if len(a) == 5 and a[0] == "comprobar" and a[1] == "h10cn":
        return comprobar_n(a[2:])
    if len(a) == 5 and a[0] == "comprobar" and a[1] == "h10dn":
        return comprobar_d(a[2:])
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main())
