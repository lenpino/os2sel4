#!/usr/bin/env python3
"""QMP driver of the H8 R1 probe in configuration A (Spec H8, R1; D-312).

Usage: h8r1_qemu.py SOCKET SERIAL_LOG OUT_DIR

Talks to the QMP socket of scripts/run-qemu.sh --imagen h8 --qmp SOCKET while
the probe (test/h8/) writes on COM2 (SERIAL_LOG). It never writes to the
guest memory. Steps:

  1. Waits for the pause line of the probe, then saves the boot screen:
     guest physical memory 0xB8000 (4000 bytes, «pmemsave») and a screen dump
     (PNG). It also saves the BIOS data area (0x400, 256 bytes) and the MADT
     whose address the probe printed.
  2. Sends «spc» (the probe continues and writes its pattern), waits for
     «H8 vga patron escrito» and saves 0xB8000 and the screen again.
  3. Waits for «H8 teclado listo» and sends every key of TECLAS with
     «send-key», one at a time; after each it waits until COM2 stops
     growing, and records the «H8 irq1» lines that arrived.
  4. Reads, with the human monitor («i» and «o»), the Miscellaneous Output
     register and the CRTC cursor registers 0x0A, 0x0B, 0x0E and 0x0F,
     restoring the CRTC index, and quits QEMU.

Leaves in OUT_DIR: vga-arranque.bin, vga-patron.bin, pantalla-*.png,
bda.bin, madt.bin, teclas.txt and monitor.txt. Exits with 0 if every step
ran, 1 otherwise.
"""

import json
import os
import re
import socket
import sys
import time

# Keys of R1: the closed list of D-309 (2) and the keys of decision 7 of H6
# (keypad, AltGr and dead keys are out). Each entry is (name, qcodes).
TECLAS = [
    ("a", ["a"]),
    ("shift_a", ["shift", "a"]),
    ("ctrl_a", ["ctrl", "a"]),
    ("ctrl_c", ["ctrl", "c"]),
    ("ctrl_z", ["ctrl", "z"]),
    ("esc", ["esc"]),
    ("f5", ["f5"]),
    ("f6", ["f6"]),
    ("f7", ["f7"]),
    ("f8", ["f8"]),
    ("f9", ["f9"]),
    ("f10", ["f10"]),
    ("f11", ["f11"]),
    ("f12", ["f12"]),
    ("inicio", ["home"]),
    ("fin", ["end"]),
    ("repag", ["pgup"]),
    ("avpag", ["pgdn"]),
    ("insert", ["insert"]),
    ("supr", ["delete"]),
    ("bloq_mayus_on", ["caps_lock"]),
    ("a_con_bloq", ["a"]),
    ("shift_a_con_bloq", ["shift", "a"]),
    ("bloq_mayus_off", ["caps_lock"]),
    ("a_sin_bloq", ["a"]),
    ("intro", ["ret"]),
    ("retroceso", ["backspace"]),
    ("tab", ["tab"]),
    ("arriba", ["up"]),
    ("abajo", ["down"]),
    ("izquierda", ["left"]),
    ("derecha", ["right"]),
    ("f1", ["f1"]),
    ("f2", ["f2"]),
    ("f3", ["f3"]),
    ("f4", ["f4"]),
]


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
        self._leer()  # greeting
        self.cmd("qmp_capabilities")

    def _leer(self):
        while True:
            linea = self.f.readline()
            if not linea:
                raise RuntimeError("QMP cerrado")
            msg = json.loads(linea)
            if "event" in msg:
                continue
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

    def hmp(self, linea):
        return self.cmd("human-monitor-command", **{"command-line": linea})


def com2(log):
    with open(log, "rb") as f:
        return f.read().decode("latin-1").replace("\r", "")


def esperar(log, patron, timeout=60):
    fin = time.time() + timeout
    rx = re.compile(patron, re.M)
    while time.time() < fin:
        m = rx.search(com2(log))
        if m:
            return m
        time.sleep(0.2)
    raise RuntimeError(f"no apareció /{patron}/ en {timeout} s")


def estable(log, quieto=0.6, timeout=10):
    """Waits until the log stops growing for «quieto» seconds."""
    fin = time.time() + timeout
    antes = len(com2(log))
    t = time.time()
    while time.time() < fin:
        time.sleep(0.1)
        ahora = len(com2(log))
        if ahora != antes:
            antes, t = ahora, time.time()
        elif time.time() - t >= quieto:
            return
    raise RuntimeError("COM2 no se estabilizó")


def puerto(q, linea):
    """Reads a port with the human monitor; returns the value as int."""
    salida = q.hmp(linea)
    m = re.search(r"=\s*(0x[0-9a-fA-F]+)", salida)
    if not m:
        raise RuntimeError(f"respuesta inesperada a «{linea}»: {salida!r}")
    return int(m.group(1), 16)


def main():
    if len(sys.argv) != 4:
        print(__doc__, file=sys.stderr)
        return 2
    sock, log, out = sys.argv[1:]
    os.makedirs(out, exist_ok=True)
    out = os.path.abspath(out)
    q = Qmp(sock)
    print("h8r1_qemu: QMP conectado:", q.cmd("query-version")["qemu"])

    # 1. Boot screen, before the pattern.
    esperar(log, r"^H8 pausa:")
    q.cmd("pmemsave", val=0xB8000, size=4000, filename=f"{out}/vga-arranque.bin")
    q.cmd("screendump", filename=f"{out}/pantalla-arranque.png", format="png")
    q.cmd("pmemsave", val=0x400, size=256, filename=f"{out}/bda.bin")
    texto = com2(log)
    m = re.search(r"^H8 acpi tabla paddr=(0x[0-9a-f]+) firma=APIC largo=(\d+)", texto, re.M)
    if m:
        q.cmd("pmemsave", val=int(m.group(1), 16), size=int(m.group(2)), filename=f"{out}/madt.bin")
    print("h8r1_qemu: pantalla de arranque guardada")

    # 2. The pattern.
    q.cmd("send-key", keys=[{"type": "qcode", "data": "spc"}])
    esperar(log, r"^H8 vga patron escrito")
    q.cmd("pmemsave", val=0xB8000, size=4000, filename=f"{out}/vga-patron.bin")
    q.cmd("screendump", filename=f"{out}/pantalla-patron.png", format="png")
    print("h8r1_qemu: patrón guardado")

    # 3. Keys through IRQ 1.
    esperar(log, r"^H8 teclado listo")
    estable(log)
    with open(f"{out}/teclas.txt", "w") as t:
        for nombre, codigos in TECLAS:
            antes = len(com2(log))
            q.cmd("send-key", keys=[{"type": "qcode", "data": c} for c in codigos], **{"hold-time": 100})
            time.sleep(0.3)
            estable(log)
            nuevas = [l for l in com2(log)[antes:].splitlines() if l.startswith("H8 irq1")]
            bytes_ = [re.search(r"byte=([0-9a-f]{2})", l).group(1) for l in nuevas if "byte=" in l]
            irqs = sorted({int(re.search(r" n=(\d+)", l).group(1)) for l in nuevas})
            t.write(f"tecla={nombre} qcodes={'+'.join(codigos)} bytes={' '.join(bytes_) or '-'} "
                    f"irqs={len(irqs)} lineas={len(nuevas)}\n")
    print("h8r1_qemu: teclas enviadas")

    # 4. Registers read from QEMU (human monitor), restoring the CRTC index.
    with open(f"{out}/monitor.txt", "w") as m:
        misc = puerto(q, "i /b 0x3cc")
        base = 0x3D4 if misc & 1 else 0x3B4
        indice = puerto(q, f"i /b 0x{base:x}")
        m.write(f"misc={misc:02x}\ncrtc_indice_previo={indice:02x}\n")
        for reg in (0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F):
            q.hmp(f"o /b 0x{base:x} 0x{reg:x}")
            m.write(f"crtc_{reg:02x}={puerto(q, f'i /b 0x{base + 1:x}'):02x}\n")
        q.hmp(f"o /b 0x{base:x} 0x{indice:x}")
        m.write(f"crtc_indice_restaurado={puerto(q, f'i /b 0x{base:x}'):02x}\n")
    print("h8r1_qemu: registros leídos desde el monitor")
    try:
        q.cmd("quit")
    except (RuntimeError, OSError):
        pass
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (RuntimeError, OSError) as e:
        print(f"h8r1_qemu: error: {e}", file=sys.stderr)
        sys.exit(1)
