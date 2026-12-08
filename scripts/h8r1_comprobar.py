#!/usr/bin/env python3
"""Checker and summary of a run of the H8 R1 probe (Spec H8, R1).

Usage: h8r1_comprobar.py A|B RUN_DIR

RUN_DIR is a folder of scripts/test-h8.sh: serial.log (COM2), com1.log and,
in A, the files of scripts/h8r1_qemu.py. Prints one line per check
(«ok», «FALLA» or «info») and the decoded values. The decoding of the VGA
registers, of the i8042 command byte and of the BIOS data area is an
interpretation of the test (no source in docs/fuentes.md, see the R1
report); the raw values are in serial.log.

Exits with 0 if every check passed, 1 if one failed, 2 on a usage error.
"""

import re
import struct
import sys
from pathlib import Path

fallas = 0


def ok(cond, texto):
    global fallas
    print(("ok     " if cond else "FALLA  ") + texto)
    if not cond:
        fallas += 1
    return cond


def info(texto):
    print("info   " + texto)


def lista(log, nombre, momento):
    """Values of «H8 vga <nombre>» after the «momento» header line."""
    bloque = log.split(f"H8 vga momento={momento} ", 1)
    if len(bloque) < 2:
        return None
    m = re.search(rf"^H8 vga {nombre} indice_previo=([0-9a-f]{{2}}) valores=([0-9a-f,]+)$", bloque[1], re.M)
    return [int(v, 16) for v in m.group(2).split(",")] if m else None


def patron(config):
    titulo = ("H8 R1 SONDA VGA " + config).encode()
    out = bytearray()
    for celda in range(2000):
        r, c = divmod(celda, 80)
        if r == 0:
            out += bytes([titulo[c] if c < len(titulo) else 0x20, 0x1F])
        else:
            out += bytes([0x20 + (7 * r + c) % 95, ((r % 8) << 4) | (1 + c % 15)])
    return bytes(out)


def fnv(b):
    h = 2166136261
    for x in b:
        h = ((h ^ x) * 16777619) & 0xFFFFFFFF
    return h


def modo(log, momento):
    misc_m = re.search(rf"^H8 vga momento={momento} misc=([0-9a-f]{{2}})", log, re.M)
    seq, crtc, gc, ac = (lista(log, n, momento) for n in ("seq", "crtc", "gc", "ac"))
    if not (misc_m and seq and crtc and gc and ac):
        return None
    misc = int(misc_m.group(1), 16)
    alto = (crtc[9] & 0x1F) + 1
    lineas = (crtc[0x12] | ((crtc[7] >> 1) & 1) << 8 | ((crtc[7] >> 6) & 1) << 9) + 1
    columnas = crtc[1] + 1
    cursor = crtc[0x0E] << 8 | crtc[0x0F]
    return {
        "misc": misc, "seq": seq, "crtc": crtc, "gc": gc, "ac": ac,
        "texto_gc6": (gc[6] & 1) == 0, "texto_ac10": (ac[0x10] & 1) == 0,
        "mapa": ["A0000-BFFFF", "A0000-AFFFF", "B0000-B7FFF", "B8000-BFFFF"][(gc[6] >> 2) & 3],
        "io_color": misc & 1, "columnas": columnas, "alto_caracter": alto, "lineas": lineas,
        "filas": lineas // alto, "ancho_caracter": 8 if seq[1] & 1 else 9,
        "desplazamiento": crtc[0x13] * 2, "inicio": crtc[0x0C] << 8 | crtc[0x0D],
        "cursor": cursor, "cursor_fila": cursor // columnas, "cursor_col": cursor % columnas,
        "cursor_forma": (crtc[0x0A] & 0x1F, crtc[0x0B] & 0x1F), "cursor_apagado": (crtc[0x0A] >> 5) & 1,
        "parpadeo_ac10": (ac[0x10] >> 3) & 1,
    }


def main():
    if len(sys.argv) != 3 or sys.argv[1] not in ("A", "B"):
        print(__doc__, file=sys.stderr)
        return 2
    config, d = sys.argv[1], Path(sys.argv[2])
    log = (d / "serial.log").read_bytes().decode("latin-1").replace("\r", "")
    com1 = (d / "com1.log").read_bytes() if (d / "com1.log").exists() else b""

    print(f"== COM2 (requisito 8 de R1), configuración {config}")
    ok("Boot config: debug_port = 0x2f8" in log, "el kernel informa debug_port = 0x2f8 en serial.log")
    ok(re.search(rf"^H8 inicio config={config} ", log, re.M) is not None, "marcador inicial «H8 inicio» en serial.log")
    m = re.search(r"^H8 com2 lcr=(0x[0-9a-f]+) mcr=(0x[0-9a-f]+) lsr=(0x[0-9a-f]+)", log, re.M)
    ok(m is not None and int(m.group(1), 16) & 0x7F == 0x03 and int(m.group(3), 16) != 0xFF,
       f"UART en 0x2F8 presente y en 8N1 (lcr, mcr, lsr = {m.groups() if m else None})")
    ok(b"H8" not in com1, f"COM1 sin líneas de la sonda ({len(com1)} bytes en com1.log)")

    print("== Modo de video (R1.2)")
    arr = modo(log, "arranque")
    if ok(arr is not None, "registros VGA del arranque presentes"):
        for k in ("misc", "texto_gc6", "texto_ac10", "mapa", "io_color", "columnas", "filas", "alto_caracter",
                  "ancho_caracter", "lineas", "desplazamiento", "inicio", "cursor_fila", "cursor_col",
                  "cursor_forma", "cursor_apagado", "parpadeo_ac10"):
            info(f"{k} = {arr[k]}")
        pat = modo(log, "patron")
        ok(pat is not None and all(pat[k] == arr[k] for k in ("misc", "seq", "crtc", "gc", "ac")),
           "los registros después del patrón son idénticos a los del arranque")
    m = re.search(r"^H8 bda disponible=1 (.*)$", log, re.M)
    if m:
        info("área de datos del BIOS: " + m.group(1))
    else:
        info("área de datos del BIOS no disponible")

    print("== Memoria VGA (R1.1)")
    m = re.search(r"^H8 untyped dispositivo cap=(\d+) paddr=(0x[0-9a-f]+) bits=(\d+) fin=(0x[0-9a-f]+) cubre_vga=1", log, re.M)
    ok(m is not None, f"untyped de dispositivo que cubre 0xB8000-0xBFFFF: {m.groups() if m else None}")
    frames = re.findall(r"^H8 vga frame slot=\d+ paddr=(0x[0-9a-f]+) vaddr=0x[0-9a-f]+ map_err=(\d+)", log, re.M)
    ok([int(p, 16) for p, _ in frames] == [0xB8000 + 0x1000 * i for i in range(8)] and all(e == "0" for _, e in frames),
       f"8 frames retipados con dirección física 0xB8000 a 0xBF000 y mapeados ({len(frames)})")
    m = re.search(r"^H8 vga patron escrito fnv_esperado=(0x[0-9a-f]+) fnv_leido=(0x[0-9a-f]+) bytes_distintos=(\d+)", log, re.M)
    esperado = patron(config)
    ok(m is not None and int(m.group(1), 16) == fnv(esperado) and m.group(1) == m.group(2) and m.group(3) == "0",
       "la sonda releyó su patrón sin diferencias y su FNV coincide con el de este comprobador")
    if config == "A":
        b = (d / "vga-patron.bin").read_bytes()
        dif = sum(1 for x, y in zip(b, esperado) if x != y)
        ok(len(b) == 4000 and dif == 0, f"QMP pmemsave 0xB8000 tras el patrón = patrón esperado ({dif} bytes distintos)")
        b = (d / "vga-arranque.bin").read_bytes()
        m = re.search(r"^H8 pantalla momento=arranque fnv=(0x[0-9a-f]+)", log, re.M)
        ok(m is not None and int(m.group(1), 16) == fnv(b),
           "QMP pmemsave 0xB8000 antes del patrón = pantalla que la sonda leyó al arrancar (FNV)")
        mon = dict(l.split("=") for l in (d / "monitor.txt").read_text().split())
        crtc = lista(log, "crtc", "patron")
        iguales = all(int(mon[f"crtc_{r:02x}"], 16) == crtc[r] for r in (0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F))
        ok(iguales and int(mon["misc"], 16) == arr["misc"] and mon["crtc_indice_restaurado"] == mon["crtc_indice_previo"],
           "registros del cursor y de inicio leídos desde el monitor de QEMU = los que leyó la sonda")

    print("== IRQ 1 e i8042 (R1.3)")
    m = re.search(r"^H8 irq1 madt override=(\d) gsi=(\d+) flags=(0x[0-9a-f]+) ioapic_indice=(-?\d+) pin=(\d+)", log, re.M)
    ok(m is not None, f"MADT leída: override={m.group(1)} gsi={m.group(2)} flags={m.group(3)} "
       f"ioapic={m.group(4)} pin={m.group(5)}" if m else "MADT leída")
    for l in re.findall(r"^H8 madt entrada tipo=2 .*$", log, re.M):
        info(l[3:])
    if config == "A" and (d / "madt.bin").exists():
        t = (d / "madt.bin").read_bytes()
        isos, off = [], 44
        while off + 2 <= len(t):
            tipo, largo = t[off], t[off + 1]
            if tipo == 2:
                bus, fuente, gsi, flags = struct.unpack_from("<BBIH", t, off + 2)
                isos.append(f"bus={bus} fuente={fuente} gsi={gsi} flags=0x{flags:x}")
            off += largo
        sonda = [l.split("largo=10 ", 1)[1] for l in re.findall(r"^H8 madt entrada tipo=2 .*$", log, re.M)]
        ok(isos == sonda and not any("fuente=1 " in i for i in isos),
           f"MADT volcada por QMP: mismas {len(isos)} entradas de override que la sonda, ninguna de la fuente 1")
    m = re.search(r"^H8 irq1 get_ioapic ioapic=(\d+) pin=(\d+) .* err=(\d+)", log, re.M)
    ok(m is not None and m.group(3) == "0", "seL4_IRQControl_GetIOAPIC aceptado" + (f" (pin {m.group(2)})" if m else ""))
    m = re.search(r"^H8 i8042 comando_inicial=([0-9a-f]{2})", log, re.M)
    if ok(m is not None, "byte de comando inicial del i8042 leído"):
        c = int(m.group(1), 16)
        info(f"comando=0x{c:02x}: irq_teclado={c & 1} irq_raton={(c >> 1) & 1} sistema={(c >> 2) & 1} "
             f"teclado_deshabilitado={(c >> 4) & 1} raton_deshabilitado={(c >> 5) & 1} traduccion={(c >> 6) & 1}")
    m = re.search(r"^H8 i8042 conjunto (.*)$", log, re.M)
    info("consulta del conjunto (0xF0 0x00): " + (m.group(1) if m else "sin línea"))
    info("inicialización hecha por la sonda: " + ("sí" if "H8 i8042 inicializado" in log else "ninguna"))
    ok("H8 teclado listo" in log, "«H8 teclado listo»")
    bytes_irq = re.findall(r"^H8 irq1 n=(\d+) estado=[0-9a-f]{2} byte=([0-9a-f]{2})", log, re.M)
    sin = re.findall(r"^H8 irq1 n=(\d+) sin_datos=1", log, re.M)
    ok(len(bytes_irq) > 0, f"bytes recibidos por IRQ 1: {len(bytes_irq)}; interrupciones sin dato: {len(sin)} {sin}")
    if config == "A":
        for l in (d / "teclas.txt").read_text().splitlines():
            info(l)
    return 1 if fallas else 0


if __name__ == "__main__":
    sys.exit(main())
