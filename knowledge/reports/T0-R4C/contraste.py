"""Check the corrected public packets against Git and the R4 findings."""
import json
import re
import subprocess
import sys
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
BASE = "28c3608"


def original(path, revision=BASE):
    return subprocess.check_output(["git", "--no-replace-objects", "show", f"{revision}:{path}"], cwd=ROOT).decode()


def query(topic):
    return json.loads(subprocess.check_output(
        [sys.executable, "-B", "knowledge/pilot/ldt.py", "query", topic], cwd=ROOT))


def check(condition, message):
    if not condition:
        raise SystemExit(message)


def span(packet, path, *statements):
    for cite in packet["sources"]:
        if cite["path"] == path and all(s in cite["quote"] for s in statements):
            check(original(path, cite["commit"]).count(cite["quote"]) == 1, f"cita no recuperable: {path}")
            return cite
    raise SystemExit(f"falta el pasaje en {path}: {statements}")


def disposition(packet, name, expected):
    record, = [p for p in packet["provisions"] if p["id"].split("@")[0] == name]
    check(set(record["scopes"].values()) == {expected}, f"vigencia incorrecta: {name}")
    return record["citation"]


def observed(cite, case):
    return dict(re.findall(rf"^S0 LDT[D]?\.{case} (\w+)=([^\r\n]+)", cite["quote"], re.M))


def main():
    packet = query("paginacion")
    replaced = disposition(packet, "D-205/acceso-supervisor", "superseded")
    check(span(packet, "docs/decisiones.md", "solo habilita los accesos implícitos de la CPU a la GDT")["id"]
          == replaced, "la exclusividad original no está identificada")
    span(packet, "docs/decisiones.md", "para que la CPU lea los descriptores", "donde solo está la región de la LDT")
    for name in ("invitado-sin-cpl0", "acceso-host", "inmutabilidad"):
        disposition(packet, "D-205/" + name, "current")
    disposition(packet, "D-205/ept-tablas", "provisional")
    print("D-205: exclusividad sustituida; obligaciones independientes y provisionalidad recuperadas")

    packet = query("limites")
    ldt2 = span(packet, "docs/investigacion/s0/2026-11-16b/LDT2.TXT", "S0 LDT.c192 apiret=0", "S0 LDT.c100 apiret=0")
    for case, size in [("c192_t0", 65536), ("c192_t1", 65536), ("c192_t2", 65536),
                       ("c100_t0", 65536), ("c100_t1", 0x9000)]:
        data = observed(ldt2, case)
        check(data.get("lsl_zf") == "1" and int(data.get("lsl", "-1"), 16) + 1 == size,
              f"medición de LDT2 insuficiente: {case}")
    print("D-275: cuatro tiles completos y uno parcial, todos con LSL exitoso")
    env = span(packet, "docs/investigacion/s0/2026-11-17b/LDTD.TXT", "S0 LDTD.entorno lsl=",
               "S0 LDTD.entorno comprometido=")
    manifest = span(packet, "docs/investigacion/s0/2026-11-17b/RECOLECCION.txt",
                    "salida=LDTD.TXT lineas=167", "commit=a96d989")
    capture = original(env["path"], env["commit"]).splitlines()
    values = observed(env, "entorno")
    check(len(capture) == 167 and sum(l.startswith("S0 LDTD.cabecera ") for l in capture) == 1
          and values.get("query_apiret") == "0" and values.get("lsl_zf") == "1"
          and int(values["lsl"], 16) == 0xA36 and int(values["comprometido"], 16) == 0xA37
          and manifest["commit"] == env["commit"], "entorno sin acreditación de una sola ejecución")
    span(packet, "docs/specs/H6b.md", "ArcaOS da el tamaño exacto (0xA37)")
    print("D-278: LSL y DosQueryMem identificados dentro de la misma captura primaria")

    packet = query("retirada")
    rules = tomllib.loads(original("docs/reglas-arquitectura.toml"))
    rule, = [r for r in rules["rule"] if r["id"] == "A8.2"]
    writer, = [w for w in rule["allowed"] if w["function"] == "ldt_escribir_tiles"]
    span(packet, "docs/reglas-arquitectura.toml", writer["function"], writer["event"], writer["operation"])
    span(packet, "docs/specs/H6b.md", "argumentos ilegibles", "devuelve un error y no se retira nada")
    check(any(i["id"] == "A8.2-D278" and i["status"] == "open" for i in packet["uncertainties"]),
          "falta el conflicto de retirada")
    print("Retirada: escritor final bajo cerrojo y límite por legibilidad recuperados")

    packet = query("medicion")
    span(packet, "docs/specs/H6b.md", "hilos de un proceso tienen la misma prioridad",
         "porque no hay `DosSetPriority`. Se revisa cuando exista.")
    span(packet, "docs/specs/H6b.md", "28,8 µs al publicar y 10,9 µs al retirar")
    print("Medición: resultado acompañado de su precondición de prioridad")


if __name__ == "__main__":
    main()
