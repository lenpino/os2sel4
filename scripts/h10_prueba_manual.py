#!/usr/bin/env python3
"""Tests of the end of the demonstration by hand of h10, without the
demonstration (round e2 of H10e, step 3): runs scripts/test-h10.sh B
--manual in a pseudo-terminal, without a window, with the folder named
<date and time>-B-prueba-<case>, and plays one of the three endings:

  completa     EXIT by VNC, then Enter: COM2 has the end of H10SH.EXE.
  incompleta   no key; Enter, then «s» to the confirmation.
  interrumpida no key; Ctrl+C in the terminal.

Usage: h10_prueba_manual.py completa|incompleta|interrumpida SALIDA.txt
Writes what the terminal showed to SALIDA.txt and exits with 0 if the
summary of the run records the expected state.
"""

import os
import pty
import re
import select
import subprocess
import sys
import time
from pathlib import Path

RAIZ = Path(__file__).resolve().parent.parent
PORT = 5974


def main():
    caso, salida = sys.argv[1], Path(sys.argv[2])
    if caso not in ("completa", "incompleta", "interrumpida"):
        print(__doc__, file=sys.stderr)
        return 2
    env = dict(os.environ, H10_ETIQUETA=f"prueba-{caso}", H10_VENTANA="0")
    pid, fd = pty.fork()
    if pid == 0:
        os.chdir(RAIZ)
        os.execvpe("bash", ["bash", "scripts/test-h10.sh", "B", "--manual"], env)
    texto = b""

    def leer_hasta(patron, limite=600):
        nonlocal texto
        fin = time.time() + limite
        rx = re.compile(patron)
        while time.time() < fin:
            if rx.search(texto.decode("utf-8", "replace")):
                return True
            r, _, _ = select.select([fd], [], [], 0.5)
            if r:
                try:
                    texto += os.read(fd, 4096)
                except OSError:
                    return bool(rx.search(texto.decode("utf-8", "replace")))
        return False

    ok = leer_hasta(r"pulse Intro")
    if ok and caso == "completa":
        subprocess.run([sys.executable, "-I", str(RAIZ / "scripts/h10.py"), "enviar", str(PORT), "EXIT"], check=False)
        # As the promoter looks at the screen before Enter: the end of
        # H10SH.EXE in COM2 of this run (the limit only stops the wait).
        log = sorted((RAIZ / "out/corridas/h10").glob(f"*-B-prueba-{caso}"))[-1] / "serial.log"
        fin = time.time() + 60
        while time.time() < fin and not re.search(rb"^os2: fin pid=1 ", log.read_bytes(), re.M):
            time.sleep(0.2)
        os.write(fd, b"\n")
    elif ok and caso == "incompleta":
        os.write(fd, b"\n")
        leer_hasta(r"\[s/N\]")
        os.write(fd, b"s\n")
    elif ok:
        os.write(fd, b"\x03")
    leer_hasta(r"demostración guardada en", 300)
    try:
        while True:
            r, _, _ = select.select([fd], [], [], 2)
            if not r:
                break
            b = os.read(fd, 4096)
            if not b:
                break
            texto += b
    except OSError:
        pass
    _, st = os.waitpid(pid, 0)
    t = texto.decode("utf-8", "replace").replace("\r", "")
    salida.write_text(t + f"\nestado de salida del script: {os.waitstatus_to_exitcode(st)}\n")
    m = re.search(r"demostración guardada en (\S+) \((\w+)\)", t)
    print(f"h10 prueba {caso}: {m.group(1) if m else 'sin carpeta'} estado={m.group(2) if m else '?'}")
    return 0 if m and m.group(2) == caso else 1


if __name__ == "__main__":
    sys.exit(main())
