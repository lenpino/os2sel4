#!/usr/bin/env python3
"""Bridge of COM1 of the images h6s (Spec H6, R6) and h6 (R8): the host side
of the keyboard of the text session.

Usage: scripts/h6s_puente.py SOCKET COM1_LOG SERIAL_LOG [h6]

Connects to the Unix socket of COM1 of the machine (QEMU in A, VMware Fusion
in B), copies every byte the machine sends to COM1_LOG and, when a marker
line appears in SERIAL_LOG (COM2), sends its input to COM1:
  «H6S teclado listo»      «oK» CR ESC[A, at once (case 13)
  «H6S carga humano listo» CARGA_HUMANO letters and CR, one every 100 ms
  «H6S carga linea listo»  CARGA_LINEA letters and CR, at once
The letters are 'a' + i % 26, the sequence h6snat checks (test/h6s/h6s.h).
With «h6» there is one marker, and it comes on COM1: H6.EXE draws the list
of keys to press (H6_LISTA of guest/h6/h6.h) on the screen, and when that
text appears in what the machine sent, the bridge sends «a», CR, ESC[A
(arrow up) and ESC O P (F1) at once, as a user would press them on ArcaOS.
With «h6bk» (Spec H6b, R7) the keys follow the waits of the probe: the
console of that image logs every text request on COM2 (OS2_TEXT_REGISTRO),
and for every new «consola: text key_read … how=1» (KbdCharIn with IO_WAIT,
which the map turns into how = 1) the bridge sends the next byte of
TECLAS_H6BK: the 95 printable characters 0x20 to 0x7E of VIOKBDM and the
nine of VIOKBD9. A read without wait (how = 0) sends nothing. One byte per
wait: the probe empties the keyboard buffer after every prompt, and the key
queue holds 32 keys.
Prints «puente: …» lines with what it sent. Ends when the socket closes.

I-2 (docs/incidencias.md; diagnosis only): the bridge also writes
puente-tiempos.txt, in the folder of COM1_LOG, with the time.monotonic() clock
in µs since the bridge started. One line per sendall, with its start, end and
bytes; one line per gap longer than HUECO_US between two reads of COM1
(attempts of recv, with or without data); and at the end a summary with the
reads, the bytes received and the longest gap. The diagnosis does not change
what is sent, when, nor how COM1 is read. Format in Tiempos.
"""

import os
import re
import signal
import socket
import sys
import time

CARGA_HUMANO = 60    # test/h6s/h6s.h, H6S_CARGA_HUMANO
CARGA_LINEA = 2000   # test/h6s/h6s.h, H6S_CARGA_LINEA
RITMO_HUMANO = 0.1   # s between keys: ten keys per second

def letras(n):
    return bytes(ord("a") + i % 26 for i in range(n)) + b"\r"

# (marker, port where it appears, bytes, interval between bytes)
MARCAS = {
    "h6s": [
        ("H6S teclado listo", "com2", b"oK\r\x1b[A", 0.0),
        ("H6S carga humano listo", "com2", letras(CARGA_HUMANO), RITMO_HUMANO),
        ("H6S carga linea listo", "com2", letras(CARGA_LINEA), 0.0),
    ],
    # guest/h6/h6.h, H6_LISTA.
    "h6": [
        ("H6: pulse en orden: a, Intro, flecha arriba, F1", "com1", b"a\r\x1b[A\x1bOP", 0.0),
    ],
}


# test/s0/viokbd/viokbd.c: manual() reads 0x20 to 0x7E, manual9() the nine of its table, in order.
TECLAS_H6BK = bytes(range(0x20, 0x7F)) + b'"#\'+:;=`|'
ESPERA_H6BK = re.compile(rb"consola: text key_read pid=\d+ tid=\d+ how=1\r?$", re.M)


class Esperas:
    """The count of «key_read … how=1» lines of COM2, read from where it stopped."""

    def __init__(self, serial):
        self.serial, self.pos, self.resto, self.n = serial, 0, b"", 0

    def contar(self):
        try:
            with open(self.serial, "rb") as f:
                f.seek(self.pos)
                d = f.read()
        except OSError:
            return self.n
        self.pos += len(d)
        d = self.resto + d
        corte = d.rfind(b"\n") + 1
        self.resto = d[corte:]
        self.n += len(ESPERA_H6BK.findall(d[:corte]))
        return self.n


class Tiempos:
    """The timing file of I-2. Every line starts with its kind:
      puente-tiempos reloj=monotonic unidad=us hueco_us=<HUECO_US> inicio=<UTC>
      envio marca="<marker>" inicio_us=<n> fin_us=<n> duracion_us=<n> bytes=<n>
      hueco desde_us=<n> hasta_us=<n> us=<n>
      resumen lecturas=<n> bytes=<n> hueco_max_us=<n> hueco_max_hasta_us=<n>
    A gap is the time between two consecutive reads of COM1; it includes the
    5 ms pause of the loop, so a gap during a sendall lasts at least as long
    as the sendall. Lines are flushed one by one: they survive if the test
    fails or kills the bridge."""

    HUECO_US = 20000

    def __init__(self, f, reloj=time.monotonic, inicio=None):
        self.f, self.reloj = f, reloj
        self.t0 = reloj()
        self.anterior = None
        self.lecturas = self.bytes = self.hueco_max = self.hueco_max_hasta = 0
        if inicio is None:
            inicio = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
        self._linea(f"puente-tiempos reloj=monotonic unidad=us hueco_us={self.HUECO_US} inicio={inicio}")

    def ahora(self):
        return self.reloj()

    def _us(self, t):
        return round((t - self.t0) * 1e6)

    def _linea(self, texto):
        self.f.write(texto + "\n")
        self.f.flush()

    def lectura(self, n):
        """A read of COM1 just returned n bytes (0: nothing was waiting)."""
        t = self.reloj()
        if self.anterior is not None:
            desde, hasta = self._us(self.anterior), self._us(t)
            hueco = hasta - desde
            if hueco > self.hueco_max:
                self.hueco_max, self.hueco_max_hasta = hueco, hasta
            if hueco > self.HUECO_US:
                self._linea(f"hueco desde_us={desde} hasta_us={hasta} us={hueco}")
        self.anterior = t
        self.lecturas += 1
        self.bytes += n

    def envio(self, marca, inicio, fin, n):
        a, b = self._us(inicio), self._us(fin)
        self._linea(f'envio marca="{marca}" inicio_us={a} fin_us={b} duracion_us={b - a} bytes={n}')

    def resumen(self):
        self._linea(f"resumen lecturas={self.lecturas} bytes={self.bytes} "
                    f"hueco_max_us={self.hueco_max} hueco_max_hasta_us={self.hueco_max_hasta}")


def terminar(_senal, _marco):
    """SIGTERM (the test kills the bridge) ends through SystemExit, so that
    main() writes the summary of Tiempos."""
    sys.exit(0)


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
    if len(sys.argv) not in (4, 5) or (len(sys.argv) == 5 and sys.argv[4] not in MARCAS and sys.argv[4] != "h6bk"):
        print(__doc__, file=sys.stderr)
        return 2
    ruta, com1, serial = sys.argv[1:4]
    imagen = sys.argv[4] if len(sys.argv) == 5 else "h6s"
    signal.signal(signal.SIGTERM, terminar)
    with open(os.path.join(os.path.dirname(os.path.abspath(com1)), "puente-tiempos.txt"), "w") as ft:
        tiempos = Tiempos(ft)
        try:
            return puente(ruta, com1, serial, imagen, tiempos)
        finally:
            tiempos.resumen()


def puente(ruta, com1, serial, imagen, tiempos):
    s = conectar(ruta)
    s.setblocking(False)
    pendientes = list(MARCAS.get(imagen, []))
    enviadas = 0
    esperas = Esperas(serial)
    recibido = bytearray()
    envio = None   # (data, interval, next index, next time, name)
    with open(com1, "wb") as salida:
        while True:
            try:
                d = s.recv(65536)
                tiempos.lectura(len(d))
                if not d:
                    break
                salida.write(d)
                salida.flush()
                recibido += d
            except BlockingIOError:
                tiempos.lectura(0)
            except OSError:
                break
            if imagen == "h6bk" and enviadas < len(TECLAS_H6BK) and esperas.contar() > enviadas:
                s.setblocking(True)
                try:
                    t_envio = tiempos.ahora()
                    s.sendall(TECLAS_H6BK[enviadas:enviadas + 1])
                    tiempos.envio(f"h6bk espera {enviadas + 1}", t_envio, tiempos.ahora(), 1)
                finally:
                    s.setblocking(False)
                print(f"puente: espera {enviadas + 1}: {TECLAS_H6BK[enviadas:enviadas + 1]!r}", flush=True)
                enviadas += 1
            if envio is None and pendientes:
                marca, puerto, datos, ritmo = pendientes[0]
                if puerto == "com1":
                    texto = recibido.decode("latin-1")
                else:
                    try:
                        texto = open(serial, "rb").read().decode("latin-1")
                    except OSError:
                        texto = ""
                if marca in texto:
                    pendientes.pop(0)
                    envio = [datos, ritmo, 0, time.time(), marca]
            if envio is not None:
                datos, ritmo, i, cuando, marca = envio
                if ritmo == 0.0:
                    try:
                        s.setblocking(True)
                        t_envio = tiempos.ahora()
                        s.sendall(datos)
                        tiempos.envio(marca, t_envio, tiempos.ahora(), len(datos))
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
