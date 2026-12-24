#!/usr/bin/env python3
"""Keys of the interactive image h8i by VNC in Fusion (Spec H8, R5; D-315).

Usage: h8i_vnc.py PORT SERIAL_LOG OUT_DIR

Connects to the VNC server of the VM on 127.0.0.1:PORT (the .vmx of the run
limits it to that address) and sends each key of the list of
scripts/h8t_qemu.py except Esc, which ends ECO.EXE and is sent at the end of
the run, and except Ctrl+c: since d2 of H10d os2 takes it as a signal, which
ends ECO.EXE, as D-316 foresaw (Spec H10, «Expectations that change in d2»);
h8t, native, still sends it. After each key it waits for the line «consola tecla …» that console
writes on COM2 (SERIAL_LOG) when key_read delivers the key to ECO.EXE, builds
the KBDKEYINFO as the map of TEXT32 does and compares it with the expected
value (the ArcaOS values of R1, D-316 and H6). A key that must give no event
(keypad 7) must not add a line. Leaves resultados-vnc.txt in OUT_DIR and
exits with 0 if every key matched, 1 otherwise.

Usage: h8i_vnc.py PORT SERIAL_LOG OUT_DIR esc
  sends only Esc and waits for its line.
"""

import os
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from h8_vnc import conectar, teclas  # noqa: E402
from h8r1_qemu import com2  # noqa: E402
from h8t_qemu import TECLAS, kbdkeyinfo, tabla_vkey  # noqa: E402

# Only whole lines: COM2 is written one character at a time.
LINEA = re.compile(r"^consola tecla [^\n]* ext=0x[0-9a-f]+(?=\n)", re.M)
CAMPOS = ("ucUniChar", "chChar", "chScan", "fbStatus", "fsState", "VKey")
ESC = (0x1B, 0x1B, 0x01, 0x40, None, 0x0F)   # fsState: the current one


def lineas(log):
    return LINEA.findall(com2(log))


def esperar_linea(log, n, timeout=10):
    fin = time.time() + timeout
    while time.time() < fin:
        ls = lineas(log)
        if len(ls) > n:
            return ls[n]
        time.sleep(0.1)
    return None


def main():
    if len(sys.argv) not in (4, 5) or (len(sys.argv) == 5 and sys.argv[4] != "esc"):
        print(__doc__, file=sys.stderr)
        return 2
    port, log, out = int(sys.argv[1]), sys.argv[2], os.path.abspath(sys.argv[3])
    os.makedirs(out, exist_ok=True)
    vkey, otro = tabla_vkey()
    s, _, _, _, _ = conectar("127.0.0.1", port)
    n = len(lineas(log))
    if len(sys.argv) == 5:
        teclas(s, ["esc"])
        linea = esperar_linea(log, n)
        leido = kbdkeyinfo(linea, vkey, otro) if linea else None
        ok = leido is not None and all(e is None or e == v for e, v in zip(ESC, leido))
        print(f"h8i_vnc: esc {'ok' if ok else 'FALLA'} {linea}")
        return 0 if ok else 1
    fallos = 0
    with open(f"{out}/resultados-vnc.txt", "w") as r:
        for nombre, codigos, esperado in TECLAS:
            # Esc ends ECO.EXE; Ctrl+c is a signal since d2 of H10d (D-316).
            if nombre in ("esc", "ctrl_c"):
                continue
            teclas(s, ["+".join(codigos)])
            if esperado is None:
                time.sleep(1.0)
                ok = len(lineas(log)) == n
                linea = f"tecla={nombre} vnc={'+'.join(codigos)} {'ok' if ok else 'FALLA'} sin_evento={int(ok)}"
            else:
                texto = esperar_linea(log, n)
                if texto is None:
                    ok, linea = False, f"tecla={nombre} vnc={'+'.join(codigos)} FALLA sin línea en COM2"
                else:
                    leido = kbdkeyinfo(texto, vkey, otro)
                    ok = leido == esperado
                    linea = (f"tecla={nombre} vnc={'+'.join(codigos)} {'ok' if ok else 'FALLA'} "
                             + " ".join(f"{c}=0x{x:02X}" for c, x in zip(CAMPOS, leido)))
                    if not ok:
                        linea += " esperado " + " ".join(f"{c}=0x{x:02X}" for c, x in zip(CAMPOS, esperado))
                    n += 1
            fallos += not ok
            r.write(linea + "\n")
            r.flush()
            print("h8i_vnc:", linea, flush=True)
    s.close()
    return 1 if fallos else 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except OSError as e:
        print(f"h8i_vnc: error: {e}", file=sys.stderr)
        sys.exit(1)
