#!/usr/bin/env python3
"""Bridge of COM1 of the image h6s (Spec H6, R6): the host side of the
keyboard of the text session.

Usage: scripts/h6s_puente.py SOCKET COM1_LOG SERIAL_LOG

Connects to the Unix socket of COM1 of the machine (QEMU in A, VMware Fusion
in B), copies every byte the machine sends to COM1_LOG and, when a marker
line appears in SERIAL_LOG (COM2), sends its input to COM1:
  «H6S teclado listo»      «oK» CR ESC[A, at once (case 13)
  «H6S carga humano listo» CARGA_HUMANO letters and CR, one every 100 ms
  «H6S carga linea listo»  CARGA_LINEA letters and CR, at once
The letters are 'a' + i % 26, the sequence h6snat checks (test/h6s/h6s.h).
Prints «puente: …» lines with what it sent. Ends when the socket closes.
"""

import socket
import sys
import time

CARGA_HUMANO = 60    # test/h6s/h6s.h, H6S_CARGA_HUMANO
CARGA_LINEA = 2000   # test/h6s/h6s.h, H6S_CARGA_LINEA
RITMO_HUMANO = 0.1   # s between keys: ten keys per second

def letras(n):
    return bytes(ord("a") + i % 26 for i in range(n)) + b"\r"

MARCAS = [
    ("H6S teclado listo", b"oK\r\x1b[A", 0.0),
    ("H6S carga humano listo", letras(CARGA_HUMANO), RITMO_HUMANO),
    ("H6S carga linea listo", letras(CARGA_LINEA), 0.0),
]


def conectar(ruta, limite=60.0):
    t0 = time.time()
    while True:
        try:
            s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            s.connect(ruta)
            return s
        except OSError:
            if time.time() - t0 > limite:
                raise
            time.sleep(0.1)


def main():
    if len(sys.argv) != 4:
        print(__doc__, file=sys.stderr)
        return 2
    ruta, com1, serial = sys.argv[1:]
    s = conectar(ruta)
    s.setblocking(False)
    pendientes = list(MARCAS)
    envio = None   # (data, interval, next index, next time, name)
    with open(com1, "wb") as salida:
        while True:
            try:
                d = s.recv(65536)
                if not d:
                    break
                salida.write(d)
                salida.flush()
            except BlockingIOError:
                pass
            except OSError:
                break
            if envio is None and pendientes:
                try:
                    texto = open(serial, "rb").read().decode("latin-1")
                except OSError:
                    texto = ""
                marca, datos, ritmo = pendientes[0]
                if marca in texto:
                    pendientes.pop(0)
                    envio = [datos, ritmo, 0, time.time(), marca]
            if envio is not None:
                datos, ritmo, i, cuando, marca = envio
                if ritmo == 0.0:
                    try:
                        s.setblocking(True)
                        s.sendall(datos)
                    finally:
                        s.setblocking(False)
                    print(f"puente: {marca}: {len(datos)} bytes de una vez", flush=True)
                    envio = None
                elif time.time() >= cuando:
                    try:
                        s.send(datos[i:i + 1])
                    except BlockingIOError:
                        pass
                    else:
                        envio[2] = i + 1
                        envio[3] = cuando + ritmo
                        if envio[2] == len(datos):
                            print(f"puente: {marca}: {len(datos)} bytes, uno cada {ritmo} s", flush=True)
                            envio = None
            time.sleep(0.005)
    return 0


if __name__ == "__main__":
    sys.exit(main())
