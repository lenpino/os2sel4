#!/usr/bin/env python3
"""Check of the PS/2 keyboard backend in configuration A (Spec H8, R4; D-309,
D-312, 1, D-316, D-317).

Usage: h8t_qemu.py QMP_SOCKET SERIAL_LOG OUT_DIR

Drives the image h8t (test/h8t/) in QEMU. After «H8T listo» on COM2 it sends
each key of TECLAS with QMP send-key and waits for the line «H8T tecla n=<i>
…» that h8tnat writes with the outputs of text.key_read. From those outputs
it builds the KBDKEYINFO of 32 bits as the map of TEXT32 does
(api/text32.toml: ucUniChar, chChar, chScan, fbStatus from ext, fsState, and
VKey from chScan with the table of the map) and compares it with the value
expected for the key:

  - the 21 readings of the ArcaOS run of R1 (docs/investigacion/h8/
    2026-12-07-r1/arcaos/VIOKBD32-TECLASH8-VENTANA.TXT, section 8 of the
    report), sent in the same order from the same state, field by field,
    fsState included;
  - Ctrl+c with the values of D-316 (fsState computed);
  - the keys of decision 7 of H6 and some printable characters, with the
    values observed in ArcaOS for H6 (docs/fuentes.md, «Scan codes de ASCII
    imprimible en ArcaOS» and «VKey en os2char2.dll»), and fsState computed
    (left Shift: 0x0002);
  - a key outside the closed list (keypad 7) that must give no event.

Leaves in OUT_DIR resultados.txt, one line per key. Exits with 0 if every key
gave exactly the expected KBDKEYINFO, 1 otherwise.
"""

import os
import re
import sys
import time
import tomllib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from h8r1_qemu import Qmp, com2, esperar  # noqa: E402

RAIZ = Path(__file__).resolve().parents[1]

# (name, qcodes, expected KBDKEYINFO or None if the key gives no event).
# KBDKEYINFO: (ucUniChar, chChar, chScan, fbStatus, fsState, VKey).
TECLAS = [
    # Decision 7 of H6 and printable characters (Insert off: fsState computed).
    ("a", ["a"], (0x61, 0x61, 0x1E, 0x40, 0x0000, 0x00)),
    ("intro", ["ret"], (0x0D, 0x0D, 0x1C, 0x40, 0x0000, 0x08)),
    ("retroceso", ["backspace"], (0x08, 0x08, 0x0E, 0x40, 0x0000, 0x05)),
    ("tab", ["tab"], (0x09, 0x09, 0x0F, 0x40, 0x0000, 0x06)),
    ("arriba", ["up"], (0x00, 0xE0, 0x48, 0x42, 0x0000, 0x16)),
    ("abajo", ["down"], (0x00, 0xE0, 0x50, 0x42, 0x0000, 0x18)),
    ("izquierda", ["left"], (0x00, 0xE0, 0x4B, 0x42, 0x0000, 0x15)),
    ("derecha", ["right"], (0x00, 0xE0, 0x4D, 0x42, 0x0000, 0x17)),
    ("f1", ["f1"], (0x00, 0x00, 0x3B, 0x42, 0x0000, 0x20)),
    ("f2", ["f2"], (0x00, 0x00, 0x3C, 0x42, 0x0000, 0x21)),
    ("f3", ["f3"], (0x00, 0x00, 0x3D, 0x42, 0x0000, 0x22)),
    ("f4", ["f4"], (0x00, 0x00, 0x3E, 0x42, 0x0000, 0x23)),
    ("exclamacion", ["shift", "1"], (0x21, 0x21, 0x02, 0x40, 0x0002, 0x00)),
    ("barra", ["slash"], (0x2F, 0x2F, 0x35, 0x40, 0x0000, 0x00)),
    ("interrogacion", ["shift", "slash"], (0x3F, 0x3F, 0x35, 0x40, 0x0002, 0x00)),
    ("punto_y_coma", ["semicolon"], (0x3B, 0x3B, 0x27, 0x40, 0x0000, 0x00)),
    # The ArcaOS run of R1, in its order (VIOKBD32-TECLASH8-VENTANA.TXT).
    ("esc", ["esc"], (0x1B, 0x1B, 0x01, 0x40, 0x0000, 0x0F)),
    ("f5", ["f5"], (0x00, 0x00, 0x3F, 0x42, 0x0000, 0x24)),
    ("f6", ["f6"], (0x00, 0x00, 0x40, 0x42, 0x0000, 0x25)),
    ("f7", ["f7"], (0x00, 0x00, 0x41, 0x42, 0x0000, 0x26)),
    ("f8", ["f8"], (0x00, 0x00, 0x42, 0x42, 0x0000, 0x27)),
    ("f9", ["f9"], (0x00, 0x00, 0x43, 0x42, 0x0000, 0x28)),
    ("f10", ["f10"], (0x00, 0x00, 0x44, 0x42, 0x0000, 0x29)),
    ("f11", ["f11"], (0x00, 0x00, 0x85, 0x42, 0x0000, 0x2A)),
    ("f12", ["f12"], (0x00, 0x00, 0x86, 0x42, 0x0000, 0x2B)),
    ("inicio", ["home"], (0x00, 0xE0, 0x47, 0x42, 0x0000, 0x14)),
    ("fin", ["end"], (0x00, 0xE0, 0x4F, 0x42, 0x0000, 0x13)),
    ("repag", ["pgup"], (0x00, 0xE0, 0x49, 0x42, 0x0000, 0x11)),
    ("avpag", ["pgdn"], (0x00, 0xE0, 0x51, 0x42, 0x0000, 0x12)),
    ("insert", ["insert"], (0x00, 0xE0, 0x52, 0x42, 0x0080, 0x1A)),
    ("supr", ["delete"], (0x00, 0xE0, 0x53, 0x42, 0x0080, 0x1B)),
    ("shift_a", ["shift", "a"], (0x41, 0x41, 0x1E, 0x40, 0x0082, 0x00)),
    ("ctrl_a", ["ctrl", "a"], (0x01, 0x01, 0x1E, 0x40, 0x0184, 0x00)),
    ("ctrl_z", ["ctrl", "z"], (0x1A, 0x1A, 0x2C, 0x40, 0x0184, 0x00)),
    ("bloq_mayus", ["caps_lock"], None),
    ("bloq_a", ["a"], (0x41, 0x41, 0x1E, 0x40, 0x00C0, 0x00)),
    ("bloq_shift_a", ["shift", "a"], (0x61, 0x61, 0x1E, 0x40, 0x00C2, 0x00)),
    ("desbloq_mayus", ["caps_lock"], None),
    ("desbloq_a", ["a"], (0x61, 0x61, 0x1E, 0x40, 0x0080, 0x00)),
    # D-316: Ctrl+c with the rule of Ctrl+letter; fsState computed (Insert on).
    ("ctrl_c", ["ctrl", "c"], (0x03, 0x03, 0x2E, 0x40, 0x0184, 0x00)),
    # Outside the closed list: keypad 7 gives no event; the next key arrives.
    ("teclado_numerico_7", ["kp_7"], None),
    ("z", ["z"], (0x7A, 0x7A, 0x2C, 0x40, 0x0080, 0x00)),
]


def tabla_vkey():
    """The VKey table of the map of TEXT32: {chScan: VKey} (D-272, 2; D-317)."""
    mapa = tomllib.loads((RAIZ / "api/text32.toml").read_text())
    for s in mapa["struct"]:
        if s["name"] == "KBDKEYINFO":
            for f in s["fields"]:
                if f["name"] == "VKey":
                    return {scan: vkey for vkey, scan in f["values"]["tabla"]}, f["values"]["else_value"]
    raise RuntimeError("no está la tabla de VKey en api/text32.toml")


def kbdkeyinfo(linea, vkey, otro):
    """KBDKEYINFO from the outputs of key_read, as the map of TEXT32 builds it."""
    v = {k: int(x, 16) for k, x in re.findall(r"(\w+)=(0x[0-9a-fA-F]+)", linea)}
    fb = {0: 0x40, 1: 0x42}[v["ext"]]
    return (v["unicode"], v["caracter"], v["scan"], fb, v["estado"], vkey.get(v["scan"], otro))


def main():
    if len(sys.argv) != 4:
        print(__doc__, file=sys.stderr)
        return 2
    qmp, log, out = sys.argv[1:]
    out = os.path.abspath(out)
    os.makedirs(out, exist_ok=True)
    vkey, otro = tabla_vkey()
    q = Qmp(qmp)
    esperar(log, r"^H8T listo$", timeout=60)
    n, fallos = 0, 0
    with open(f"{out}/resultados.txt", "w") as r:
        for nombre, codigos, esperado in TECLAS:
            q.cmd("send-key", keys=[{"type": "qcode", "data": c} for c in codigos], **{"hold-time": 50})
            if esperado is None:
                time.sleep(0.5)
                hay = re.search(rf"^H8T tecla n={n} ", com2(log), re.M)
                ok = hay is None
                linea = f"tecla={nombre} qcodes={'+'.join(codigos)} {'ok' if ok else 'FALLA'} sin_evento={int(ok)}"
            else:
                # Only a whole line: COM2 is written one character at a time.
                m = esperar(log, rf"^H8T tecla n={n} [^\n]* ext=0x[0-9a-f]+\n", timeout=10)
                leido = kbdkeyinfo(m.group(0), vkey, otro)
                ok = leido == esperado
                campos = ("ucUniChar", "chChar", "chScan", "fbStatus", "fsState", "VKey")
                linea = (f"tecla={nombre} qcodes={'+'.join(codigos)} {'ok' if ok else 'FALLA'} n={n} "
                         + " ".join(f"{c}=0x{x:02X}" for c, x in zip(campos, leido)))
                if not ok:
                    linea += " esperado " + " ".join(f"{c}=0x{x:02X}" for c, x in zip(campos, esperado))
                n += 1
            if not ok:
                fallos += 1
            r.write(linea + "\n")
            r.flush()
            print("h8t_qemu:", linea, flush=True)
    esperar(log, r"^H8T fin", timeout=20)
    return 1 if fallos else 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (RuntimeError, OSError) as e:
        print(f"h8t_qemu: error: {e}", file=sys.stderr)
        sys.exit(1)
