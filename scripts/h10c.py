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
  h10c.py teclas h10de vnc PORT COM1_LOG OUT_DIR
  h10c.py comprobar h10de COM1_LOG COM2_LOG OUT_DIR

The test image h10de (Spec H10, H10d, d2, part 2 e and f;
test/h10de/README.md) writes «S0 H10DE.<case> <field>=<value>» on COM1;
comprobar h10de checks them against ESPERADO_E and the counters of the
servers on COM2.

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
    # c1: without Ctrl+C since d2 of H10d, which is a signal with os2 subscribed
    # (Spec H10, «Expectations that change in d2»); its cases are in h10de.
    (mark("H10C", "c1.controls"), "A<ctrl-a><up><left><f1><f3><ret>", 0),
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
    # d10: only Ctrl+C. Since d2 of H10d it ends H10LEE.EXE, as in ArcaOS
    # (Spec H10, «Expectations that change in d2»).
    (mark("H10LEE", "d10.ctrlc"), "<ctrl-c>", 0),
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
# The test image h10de (Spec H10, H10d, d2, part 2 e and f;
# test/h10de/README.md): markers «S0 H10DE.<case> wait=1» on COM1. The stop
# points need no key; only these cases do.
PASOS_E = [
    (mark("H10DE", "p3.con", "wait"), "ok<ret>", 0),
    (mark("H10DE", "k1.loop", "wait"), "<ctrl-c>", 0),
    (mark("H10DE", "k2.read", "wait"), "abc<ctrl-c>", 0),
    (mark("H10DE", "k2b.read", "wait"), "ok<ret>", 0),
    (mark("H10DE", "k3.kbd", "wait"), "<ctrl-c>", 0),
    (mark("H10DE", "k3b.kbd", "wait"), "k", 0),
]
PASOS_POR_IMAGEN = {"h10c": PASOS, "h10cn": PASOS_N, "h10dn": PASOS_D, "h10de": PASOS_E}
FIN = {"h10c": r"S0 H10C\.fin ok=1", "h10cn": r"H10CN fin", "h10dn": r"H10DN (OK|FALLA)",
       "h10de": r"S0 H10DE\.fin ok=1"}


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
    "c1.controls": leido(b"A\x01" + CRLF),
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
    # H10LEE.EXE ends at d10 by rule 7 (KILLPROC without a handler); H10C.EXE
    # continues its own KILLPROC once, after DosExecPgm returns (rule 4).
    "lee": {"set_rc": "0", "exec_rc": "0", "code_terminate": "0x00000003", "code_result": "0x00000000",
            "signals": "1", "signal_type": "3", "unset_rc": "0"},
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
# H10LEE: the fields that differ from ArcaOS by nature (time, CPU). Since d2
# of H10d, d10 is compared with ArcaOS again: the program ends there, so the
# read gives no fields and there is no «fin».
LEE_IGNORADOS = {"ms"}
LEE_SIN_CAMPOS = {"d10.ctrlc": ("rc", "pcb", "bytes")}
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
# clears, a read and a wait that finish normally; without a subscriber,
# console delivers the key 0x03 (with os2 subscribed it is a signal, D-348).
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


# --- h10de (Spec H10, H10d, d2, part 2 e and f) -------------------------------------------
#
# Fields of a case (test/h10de/h10de.c): rc, d (deliveries to the handler in the
# case), antes (1: the first delivery ran before the program's next instruction,
# I6), tipo (ExceptionInfo[0] of the last one), prof (deepest nesting).
TC_EXIT, TC_KILLPROCESS = "0", "3"


def caso_e(rc, d="1", antes="1", prof="1", **otros):
    c = {"rc": str(rc), "d": str(d), "antes": str(antes), "tipo": "1", "prof": str(prof)}
    c.update({k: str(v) for k, v in otros.items()})
    return c


def sin_senal(rc=0, **otros):
    c = {"rc": str(rc), "d": "0", "antes": "0"}
    c.update({k: str(v) for k, v in otros.items()})
    return c


ESPERADO_E = {
    # P1 and P2: the wait is cancelled; rule 6 gives 95, and 322 for DosSleep.
    "p1.con": caso_e(95, n=0),
    "p1.pipe": caso_e(95, n=0),
    "p1.sleep": caso_e(322),
    "p1.child": caso_e(95, fin_rc=0, fin_result=7),
    "p1.thread": caso_e(95, fin_rc=0),
    "p1.mutex": caso_e(95, fin_rc=0),
    "p2.child": caso_e(95, fin_rc=0, fin_result=7),
    "p2.thread": caso_e(95, fin_rc=0),
    "p2.mutex": caso_e(95, fin_rc=0),
    # P3: the call finishes normally; the signal comes before the next instruction.
    "p3.con": caso_e(0, n=4),
    "p3.pipe": caso_e(0, n=1),
    "p3.sleep": caso_e(0),
    "p3.child": caso_e(0, fin_rc=0, fin_result=6),
    "p3.thread": caso_e(0, fin_rc=0),
    "p3.mutex": caso_e(0, fin_rc=0),
    # DosWrite blocked in a full pipe (d3, step 1; not observed in ArcaOS): at
    # P1, 95 (rule 6) and no byte enters; at P3, rc 0 and every byte, once.
    # sig: the byte z written after the case comes back alone.
    # The counts start at 0xEEEEEEEE: DosRead with 95 writes 0 (D-128, precision
    # of 24 December 2026); DosWrite with 95 leaves it unwritten (current
    # behaviour, not observed in ArcaOS).
    "p1.write": caso_e(95, n=0xEEEEEEEE, lleno=64, vaciado=64, solo_f=1, sig_n=1, sig="0x0000007A"),
    "p3.write": caso_e(0, n=72, leidos=72, iguales=1, sig_n=1, sig="0x0000007A"),
    # P4 and P5: a loop; at P5 the second key merges (rule 4).
    "p4.loop": caso_e(0),
    "p5.merge": caso_e(0),
    # P6 (rule 4 and 5): held until the acknowledgement (nested) or the return (depth 1).
    "p6.before_ack": caso_e(0, d=2, prof=2),
    "p6.after_ack": caso_e(0, d=2, prof=2),
    "p6.no_ack": caso_e(0, d=2, prof=1),
    # P7: the end of the child in the same turn. Before the reply, the wait is
    # cancelled (95) and a second DosWaitChild takes the end; after it, rc 0.
    # A synchronous DosExecPgm is never interrupted (rule 4).
    "p7.wait_before": caso_e(95, fin_rc=0, terminate=TC_KILLPROCESS, result=0),
    "p7.wait_after": caso_e(0, fin_rc=0, terminate=TC_KILLPROCESS, result=0),
    "p7.exec_before": caso_e(0, terminate=TC_EXIT, result=9),
    "p7.exec_after": caso_e(0, terminate=TC_EXIT, result=9),
    # P8: the child has the focus. Before its end the key is its own; after it
    # the child is ending and the key goes to the parent (rule 2).
    "p8.before": sin_senal(terminate=TC_EXIT, result=8),
    "p8.after": caso_e(0, terminate=TC_EXIT, result=8),
    # P9: the same with DosKillProcess from the parent.
    "p9.before": sin_senal(fin_rc=0, terminate=TC_KILLPROCESS, result=0),
    "p9.after": caso_e(0, fin_rc=0, terminate=TC_KILLPROCESS, result=0),
    # Rule 7: no handler, XCPT_CONTINUE_SEARCH, and a nested fault (BUG-014).
    "n1.none": sin_senal(terminate=TC_KILLPROCESS, result=0),
    "n3.search": sin_senal(terminate=TC_KILLPROCESS, result=0),
    "x1.nested": sin_senal(terminate=TC_KILLPROCESS, result=0),
    # Rule 9 (part 2 f): the same sum after every interruption.
    "f1.x87": {"d": "100", "distintas": "0", "dentro_min": "1", "vueltas_min": "1"},
    # The real key by VNC: a loop, a read whose line is dropped, and the next read.
    "k1.loop": caso_e(0),
    "k2.read": caso_e(95, n=0),
    "k2b.read": {"rc": "0", "bytes": '"6F 6B 0D 0A"'},
    # KbdCharIn: 95 [PROV] (Spec H10, «Expectations that change in d2»); then the key k.
    "k3.kbd": caso_e(95),
    "k3b.kbd": {"rc": "0"},
}
SERVIDORES_E = ("console", "pipes", "time", "os2")


def comprobar_e(args):
    log1, log2, out = args
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    texto, com2 = com1(log1), com1(log2)
    v = {caso: dict(campos) for caso, campos in valores(texto, "H10DE").items()}
    lineas, fallas = [], 0

    def anotar(ok, msg):
        nonlocal fallas
        lineas.append(("ok    " if ok else "FALLA ") + msg)
        fallas += 0 if ok else 1

    for caso, campos in ESPERADO_E.items():
        visto = v.get(caso, {})
        dif = {k: (visto.get(k), e) for k, e in campos.items() if visto.get(k) != e}
        anotar(not dif, f"{caso} {' '.join(f'{k}={visto.get(k)}' for k in campos)}"
               + ("" if not dif else f" esperado {' '.join(f'{k}={e}' for k, (_, e) in dif.items())}"))
    # The KBDKEYINFO of k3b: chChar 0x6B and chScan 0x25 (the key k, as a2.key of h10c).
    info = v.get("k3b.kbd", {}).get("info", '""').strip('"').split()
    anotar(len(info) >= 5 and int(info[2], 16) == 0x6B and int(info[4], 16) == 0x25,
           f"k3b.kbd info={' '.join(info[:6])} chChar=0x6B chScan=0x25")
    anotar(v.get("fin", {}).get("unset_rc") == "0", "fin unset_rc=0")
    anotar(v.get("fin", {}).get("ok") == "1", "fin ok=1")
    # The end of H10DE.EXE itself, pid 1: a normal exit with 0.
    anotar(re.search(r"^os2: fin pid=1 motivo=exit codigo=0\r?$", com2, re.M) is not None,
           "COM2: os2: fin pid=1 motivo=exit codigo=0")
    # The children of rule 7: the end of an unresolved XCPT_SIGNAL, three times.
    n = len(re.findall(r"^os2: fin pid=\d+ motivo=xcpt causa=1 numero=0xc0010003 ", com2, re.M))
    anotar(n == 3, f"COM2: tres fines sin resolver de XCPT_SIGNAL (vistos {n})")
    # x1.nested (BUG-014): the access violation of the handler of the child,
    # then the end of that child with the first cause, 0xc0010003.
    m = re.search(r"^os2: excepcion pid=(\d+) .*numero=0xc0000005\b.*$", com2, re.M)
    fin = m and re.search(rf"^os2: fin pid={m.group(1)} motivo=xcpt causa=1 numero=0xc0010003 ",
                          com2[m.end():], re.M)
    anotar(fin is not None, "COM2: x1.nested, excepción 0xc0000005 del hijo y después su fin con 0xc0010003"
           + ("" if m is None else f" (pid {m.group(1)})"))
    anotar("marco invalido" not in com2, "ninguna línea «marco invalido» en COM2")
    # Level 3 of section 5: the last line of each server, after the last end.
    rx = re.compile(r"^(\w+): prueba diferidas=(\d+) respondidas=(\d+) descartadas=(\d+) pendientes=(\d+) "
                    r"marcas=(\d+)\r?$", re.M)
    ultimas = {}
    for m in rx.finditer(com2):
        ultimas[m.group(1)] = tuple(int(x) for x in m.groups()[1:])
    for s in SERVIDORES_E:
        c = ultimas.get(s)
        ok = c is not None and c[0] == c[1] + c[2] and c[3] == 0 and c[4] == 0
        anotar(ok, f"contadores {s}: " + ("sin línea" if c is None else
               f"diferidas={c[0]} respondidas={c[1]} descartadas={c[2]} pendientes={c[3]} marcas={c[4]}"))
    for p in ("informe interno", "os2: senal suscripcion falla"):
        anotar(p not in com2, f"ninguna línea «{p}» en COM2")
    with open(out / "comprobacion.txt", "w") as f:
        f.write("\n".join(lineas) + "\n")
        f.write(f"h10de: {len(lineas) - fallas} de {len(lineas)} ok, {fallas} fallas\n")
    print(f"h10de comprobar: {len(lineas) - fallas} de {len(lineas)} ok, {fallas} fallas ({out / 'comprobacion.txt'})")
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
                     ("a       b\r\n", "Tab"), ("A^A\r\n", "^X sin flechas ni F1/F3"),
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
            anotar(propio.get(campo) == valor, f"H10LEE.{caso} {campo}={propio.get(campo)} ArcaOS={valor}")
    for caso, campos in LEE_SIN_CAMPOS.items():
        propio = dict(lee.get(caso, []))
        for campo in campos:
            anotar(campo not in propio, f"H10LEE.{caso} sin {campo} (terminó, como en ArcaOS)")
    anotar("fin" not in lee, "sin H10LEE.fin (terminó en d10, como en ArcaOS)")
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
    if len(a) == 6 and a[0] == "teclas" and a[1] in ("h10c", "h10cn", "h10dn", "h10de") and a[2] in ("qmp", "vnc"):
        return teclas(a[1:])
    if len(a) == 4 and a[0] == "comprobar" and a[1] == "h10c":
        return comprobar(a[2:])
    if len(a) == 5 and a[0] == "comprobar" and a[1] == "h10cn":
        return comprobar_n(a[2:])
    if len(a) == 5 and a[0] == "comprobar" and a[1] == "h10dn":
        return comprobar_d(a[2:])
    if len(a) == 5 and a[0] == "comprobar" and a[1] == "h10de":
        return comprobar_e(a[2:])
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main())
