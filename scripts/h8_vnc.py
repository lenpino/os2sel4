#!/usr/bin/env python3
"""Minimal VNC (RFB 3.8) client for the H8 R1 probe in Fusion (Spec H8, R1,
item 4; D-312, 3): checks whether the VNC server of the VM is a usable path
to inject keys automatically and to capture the screen.

Usage:
  h8_vnc.py HOST PORT info
  h8_vnc.py HOST PORT captura OUT.png
  h8_vnc.py HOST PORT teclas NAME[+NAME...] ...

info prints the version and security types the server offers. captura
saves one full framebuffer update as PNG. teclas sends every combination:
the keys of a combination are pressed in order and released in reverse,
with 100 ms held and 400 ms between combinations. NAME is a key of KEYSYMS.
Only the security type None (1) is supported. Exits with 0 on success, 1 on
a protocol or connection failure (the message says which), 2 on a usage
error.
"""

import socket
import struct
import sys
import time
import zlib

# X11 keysyms (the RFB protocol uses them for KeyEvent).
KEYSYMS = {
    "spc": 0x20, "a": 0x61, "c": 0x63, "z": 0x7A,
    "shift": 0xFFE1, "ctrl": 0xFFE3, "esc": 0xFF1B, "caps_lock": 0xFFE5,
    "ret": 0xFF0D, "backspace": 0xFF08, "tab": 0xFF09,
    "home": 0xFF50, "left": 0xFF51, "up": 0xFF52, "right": 0xFF53, "down": 0xFF54,
    "pgup": 0xFF55, "pgdn": 0xFF56, "end": 0xFF57, "insert": 0xFF63, "delete": 0xFFFF,
    # Spec H8, R5: the keys of scripts/h8t_qemu.py that R1 did not send.
    "1": 0x31, "slash": 0x2F, "semicolon": 0x3B, "kp_7": 0xFFB7,
}
for _n in range(1, 13):
    KEYSYMS[f"f{_n}"] = 0xFFBE + _n - 1


class Error(Exception):
    pass


def recv(s, n):
    b = b""
    while len(b) < n:
        c = s.recv(n - len(b))
        if not c:
            raise Error(f"conexión cerrada (esperaba {n} bytes, llegaron {len(b)})")
        b += c
    return b


def saludo(host, port):
    s = socket.create_connection((host, port), timeout=10)
    version = recv(s, 12)
    if not version.startswith(b"RFB "):
        raise Error(f"no es RFB: {version!r}")
    s.sendall(b"RFB 003.008\n")
    n = recv(s, 1)[0]
    if n == 0:
        largo = struct.unpack(">I", recv(s, 4))[0]
        raise Error("el servidor rechazó la conexión: " + recv(s, largo).decode("latin-1"))
    tipos = list(recv(s, n))
    return s, version.decode().strip(), tipos


def conectar(host, port):
    s, version, tipos = saludo(host, port)
    if 1 not in tipos:
        raise Error(f"{version}: sin el tipo de seguridad None; tipos ofrecidos {tipos}")
    s.sendall(b"\x01")
    resultado = struct.unpack(">I", recv(s, 4))[0]
    if resultado != 0:
        raise Error(f"SecurityResult={resultado}")
    s.sendall(b"\x01")  # ClientInit, shared
    w, h = struct.unpack(">HH", recv(s, 4))
    recv(s, 16)
    nombre = recv(s, struct.unpack(">I", recv(s, 4))[0]).decode("latin-1")
    return s, w, h, nombre, version


def captura(s, w, h, ruta):
    # 32 bits per pixel, true colour, red << 16, green << 8, blue.
    s.sendall(struct.pack(">BxxxBBBBHHHBBBxxx", 0, 32, 24, 0, 1, 255, 255, 255, 16, 8, 0))
    s.sendall(struct.pack(">BxHi", 2, 1, 0))  # raw only
    s.sendall(struct.pack(">BBHHHH", 3, 0, 0, 0, w, h))
    fb = bytearray(w * h * 3)
    while True:
        tipo = recv(s, 1)[0]
        if tipo == 2:      # bell
            continue
        if tipo == 3:      # server cut text
            recv(s, 3)
            recv(s, struct.unpack(">I", recv(s, 4))[0])
            continue
        if tipo != 0:
            raise Error(f"mensaje del servidor no esperado: {tipo}")
        recv(s, 1)
        rects = struct.unpack(">H", recv(s, 2))[0]
        for _ in range(rects):
            x, y, rw, rh, enc = struct.unpack(">HHHHi", recv(s, 12))
            if enc != 0:
                raise Error(f"codificación no pedida: {enc}")
            datos = recv(s, rw * rh * 4)
            for fila in range(rh):
                for col in range(rw):
                    p = (fila * rw + col) * 4
                    q = ((y + fila) * w + x + col) * 3
                    fb[q] = datos[p + 2]
                    fb[q + 1] = datos[p + 1]
                    fb[q + 2] = datos[p]
        break
    crudo = b"".join(b"\x00" + bytes(fb[f * w * 3:(f + 1) * w * 3]) for f in range(h))

    def bloque(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

    with open(ruta, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + bloque(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                + bloque(b"IDAT", zlib.compress(crudo)) + bloque(b"IEND", b""))


def teclas(s, combos):
    for combo in combos:
        syms = [KEYSYMS[k] for k in combo.split("+")]
        for k in syms:
            s.sendall(struct.pack(">BBxxI", 4, 1, k))
        time.sleep(0.1)
        for k in reversed(syms):
            s.sendall(struct.pack(">BBxxI", 4, 0, k))
        time.sleep(0.4)


def main():
    if len(sys.argv) < 4:
        print(__doc__, file=sys.stderr)
        return 2
    host, port, orden = sys.argv[1], int(sys.argv[2]), sys.argv[3]
    if orden == "info":
        s, version, tipos = saludo(host, port)
        print(f"h8_vnc: {version} tipos_de_seguridad={tipos}")
        s.close()
        return 0
    if orden == "captura" and len(sys.argv) == 5:
        # Without the window (nogui), Fusion may close the first connection
        # after the framebuffer request, right after the VM starts; the
        # capture is retried a few times, 2 s apart.
        for i in range(5):
            try:
                s, w, h, nombre, version = conectar(host, port)
                captura(s, w, h, sys.argv[4])
                break
            except (Error, OSError) as e:
                if i == 4:
                    raise
                print(f"h8_vnc: reintento {i + 1} de la captura tras «{e}»", file=sys.stderr)
                time.sleep(2)
        print(f"h8_vnc: {version} «{nombre}» {w}x{h} guardado en {sys.argv[4]}")
        return 0
    if orden == "teclas" and len(sys.argv) > 4:
        for combo in sys.argv[4:]:
            for k in combo.split("+"):
                if k not in KEYSYMS:
                    print(f"h8_vnc: tecla desconocida «{k}»", file=sys.stderr)
                    return 2
        s, w, h, nombre, version = conectar(host, port)
        teclas(s, sys.argv[4:])
        print(f"h8_vnc: {version} «{nombre}» enviadas {len(sys.argv) - 4} combinaciones")
        return 0
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (Error, OSError) as e:
        print(f"h8_vnc: error: {e}", file=sys.stderr)
        sys.exit(1)
