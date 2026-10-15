#!/usr/bin/env python3
"""Recorte de líneas del registro de COM1 de la imagen S7 (Spec S7, R6).

Lo que precede a la primera aparición de «S7 consola» es salida del firmware
y se descarta (S7, decisión de implementación 4). Desde ahí, el registro debe
ser una secuencia de líneas completas terminadas en «\\r\\n», sin ningún otro
byte: «S7 consola», «S7 hola», la línea de 440 bytes y 20 líneas «S7 A » y
20 «S7 B » de 400 bytes, con un solo carácter de relleno. Las líneas de
s7test van en su orden (hola, 440, A); las de s7peer pueden intercalarse.
Ninguna línea del registro empieza por «S3 » (la depuración no va a COM1).

Uso: com1_lineas.py <com1.log>. Termina con 0 si el registro cumple; si no,
imprime el primer problema y termina con 1.
"""

import sys

SALUDO = b"S7 consola"
HOLA = b"S7 hola"
L440 = b"S7 L440 " + b"x" * (440 - 8 - 2)
LINEA_A = b"S7 A " + b"A" * 393
LINEA_B = b"S7 B " + b"B" * 393
LINEAS_POR_PROCESO = 20


def verificar(datos: bytes) -> str | None:
    """Devuelve None si el registro cumple, o la descripción del problema."""
    for n, linea in enumerate(datos.split(b"\n"), 1):
        if linea.startswith(b"S3 "):
            return f"línea {n} con prefijo «S3 »: la depuración llegó a COM1"
    inicio = datos.find(SALUDO)
    if inicio < 0:
        return "falta «S7 consola»"
    resto = datos[inicio:]
    if not resto.endswith(b"\r\n"):
        return "el registro no termina en una línea completa"
    lineas = resto[:-2].split(b"\r\n")
    if lineas[0] != SALUDO:
        return "«S7 consola» no es una línea completa"

    cuenta = {HOLA: 0, L440: 0, LINEA_A: 0, LINEA_B: 0}
    for n, linea in enumerate(lineas[1:], 2):
        if linea in cuenta:
            if linea == L440 and cuenta[HOLA] == 0:
                return "la línea de 440 bytes llegó antes que «S7 hola»"
            if linea == LINEA_A and cuenta[L440] == 0:
                return "una línea «S7 A» llegó antes que la de 440 bytes"
            cuenta[linea] += 1
        elif linea[:5] in (b"S7 A ", b"S7 B "):
            return (f"línea {n} («{linea[:5].decode()}») incompleta o con otro relleno: "
                    f"{len(linea) + 2} bytes con «\\r\\n»")
        else:
            return f"línea {n} inesperada después de «S7 consola»: {linea[:40]!r}"

    esperado = {HOLA: 1, L440: 1, LINEA_A: LINEAS_POR_PROCESO, LINEA_B: LINEAS_POR_PROCESO}
    nombres = {HOLA: "S7 hola", L440: "440 bytes", LINEA_A: "S7 A", LINEA_B: "S7 B"}
    for linea, n in esperado.items():
        if cuenta[linea] != n:
            return f"{cuenta[linea]} líneas «{nombres[linea]}», se esperaban {n}"
    return None


def main() -> int:
    if len(sys.argv) != 2:
        print("uso: com1_lineas.py <com1.log>", file=sys.stderr)
        return 2
    with open(sys.argv[1], "rb") as f:
        problema = verificar(f.read())
    if problema:
        print(f"com1.log: {problema}")
        return 1
    print("com1.log: líneas completas y en orden")
    return 0


if __name__ == "__main__":
    sys.exit(main())
