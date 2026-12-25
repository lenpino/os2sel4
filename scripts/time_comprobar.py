#!/usr/bin/env python3
"""Check of the boot lines of the time server in COM2 (Spec ST, R2).

Usage: scripts/time_comprobar.py <serial.log> <A|B>
Exits with 0 and prints one summary line if the COM2 log holds, in this
order and once each:
  «time: tsc hz=<n> bootinfo_mhz=<n> invariante=<0|1>» with n > 0,
  «time: aviso: el contador no es invariante» if and only if invariante=0,
  «time: irq temprana descartada us=<n>» zero or more times (Spec H6,
  decision of the stop of R2: the IRQ probe drops an interrupt that arrives
  early; since the correction of 2 December 2026 it carries the µs measured
  and the probe rearms, at most 3 times, so at most 4 such lines),
  «time: irq pin=<p> observada» with p the pin expected for the configuration,
  «S3 servidor time listo»,
and no other line starting with «time: ». In B the counter must be invariant
(no warning). These checks compensate the ST masks of
scripts/compare-baseline.py, which drop the four lines.

Late waits (I-8 of docs/incidencias.md, servers/time/late.h): the lines
«time: medida tarde …» may appear anywhere after the boot lines. They do not
make the check fail: they must have the form of TARDE, at most
LATE_MAX_EVENT_LINES of them and then at most one limit line LIMITE_TARDE,
and the summary line then ends with «; aviso: <n> esperas tardías (I-8)».
scripts/ci.sh repeats them as warnings in its summary, because
scripts/compare-baseline.py drops them.
"""

import re
import sys

TSC = re.compile(r"^time: tsc hz=(\d+) bootinfo_mhz=(\d+) invariante=([01])$")
AVISO = "time: aviso: el contador no es invariante"
IRQ = re.compile(r"^time: irq pin=(\d+) observada$")
DESCARTE = re.compile(r"^time: irq temprana descartada us=\d+$")
LISTO = "S3 servidor time listo"
TARDE_PREFIJO = "time: medida tarde "
TARDE = re.compile(r"^time: medida tarde clase=(perdida|irq_tardia|a_tiempo) retraso_us=\d+ "
                   r"armado=(ninguno|irq|wait|cancel|drop|alarm|exit) cuenta=\d+ cuenta_us=\d+ "
                   r"desde_carga_us=\d+ vencida_sin_irq_us=\d+ edad_ms=\d+ menores=\d+ menores_max_us=\d+$")
# LATE_MAX_EVENT_LINES of servers/time/late.h.
TARDE_MAX = 4
LIMITE_TARDE = f"time: medida tarde limite lineas={TARDE_MAX}"

# Pin of IRQ 0 of the PIT in the IOAPIC, by configuration (servers.toml; ISA
# override of the MADT in QEMU and Fusion).
PIN_ESPERADO = {"A": 2, "B": 2}
# Configurations whose counter must be invariant.
INVARIANTE_EXIGIDO = {"B"}


def tardias(texto):
    """The lines of late waits of texto (I-8), and None or the reason they are malformed."""
    lineas = [l for l in texto.replace("\r", "").split("\n") if l.startswith(TARDE_PREFIJO)]
    eventos = [l for l in lineas if TARDE.match(l)]
    limites = [l for l in lineas if l == LIMITE_TARDE]
    if len(eventos) + len(limites) != len(lineas):
        return lineas, "línea de espera tardía mal formada: " + next(
            l for l in lineas if not TARDE.match(l) and l != LIMITE_TARDE)
    if len(eventos) > TARDE_MAX or len(limites) > 1:
        return lineas, f"más de {TARDE_MAX} líneas de esperas tardías o más de una línea de límite"
    if limites and (len(eventos) != TARDE_MAX or lineas[-1] != LIMITE_TARDE):
        return lineas, f"la línea de límite debe seguir a {TARDE_MAX} líneas de esperas tardías"
    return lineas, None


def verificar(texto, config):
    """None if the time lines are valid for config, else the reason."""
    _, error = tardias(texto)
    if error is not None:
        return error
    lineas = [l for l in texto.replace("\r", "").split("\n")
              if (l.startswith("time: ") and not l.startswith(TARDE_PREFIJO)) or l == LISTO]
    if not lineas or not TSC.match(lineas[0]):
        return "falta «time: tsc …» como primera línea de time"
    m = TSC.match(lineas[0])
    hz, invariante = int(m.group(1)), m.group(3) == "1"
    if hz == 0:
        return "calibración nula (hz=0)"
    if config in INVARIANTE_EXIGIDO and not invariante:
        return f"en {config} el contador debe ser invariante"
    if lineas.count(AVISO) != (0 if invariante else 1):
        return "el aviso de contador no invariante no corresponde a invariante=" + m.group(3)
    esperadas = [lineas[0]] + ([] if invariante else [AVISO])
    resto = lineas[len(esperadas):]
    if lineas[:len(esperadas)] != esperadas:
        return "el aviso de contador no invariante no corresponde a invariante=" + m.group(3)
    while resto and DESCARTE.match(resto[0]):
        resto = resto[1:]
    if not resto or not IRQ.match(resto[0]):
        return "falta «time: irq pin=<n> observada» después de la calibración"
    pin = int(IRQ.match(resto[0]).group(1))
    if pin != PIN_ESPERADO[config]:
        return f"pin {pin} observado; se esperaba {PIN_ESPERADO[config]} en {config}"
    if resto[1:] != [LISTO]:
        return "líneas de time inesperadas: " + " | ".join(resto[1:])
    return None


def main(argv):
    if len(argv) != 3 or argv[2] not in PIN_ESPERADO:
        print("uso: time_comprobar.py <serial.log> <A|B>", file=sys.stderr)
        return 2
    with open(argv[1], encoding="latin-1") as f:
        texto = f.read()
    error = verificar(texto, argv[2])
    if error is not None:
        print(f"time: {error}")
        return 1
    m = TSC.search("\n".join(l for l in texto.replace("\r", "").split("\n") if l.startswith("time: tsc")))
    lineas, _ = tardias(texto)
    aviso = f"; aviso: {len(lineas)} esperas tardías (I-8)" if lineas else ""
    print(f"time: calibración hz={m.group(1)} invariante={m.group(3)}, irq por el pin {PIN_ESPERADO[argv[2]]}{aviso}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
