#!/usr/bin/env python3
"""Volcado de importaciones y compresión de páginas de un LX (Spec S1, R9).

Interpreta la salida de `wdump -f -p` de Open Watcom. No lee el formato LX por
su cuenta: módulos, ordinales y tipos de página son los que informa wdump.

Salida: una línea por importación («MÓDULO.ordinal» o «MÓDULO.nombre»), sin
repetir y ordenadas por módulo y luego por ordinal. Antes van comentarios con
el archivo y el método de compresión de sus páginas (D-44).
"""

import re
import subprocess
import sys
from collections import Counter
from pathlib import Path

# Tipos de página que nombra wdump. La correspondencia con los métodos de D-44
# se limita a lo que D-44 afirma: páginas sin comprimir e iteradas (EXEPACK:1).
PAGE_KINDS = ("Valid", "Iterated", "Invalid", "Zeroed", "Range", "Compressed")
UNCOMPRESSED = {"Valid", "Invalid", "Zeroed", "Range"}
METHOD = {"Iterated": "EXEPACK:1 (iterativo)", "Compressed": "Compressed (según wdump)"}

RE_PAGE = re.compile(r"^\s*page #\s*\d+\s+map page = \w+H size = \w+H flgs = (\w+)H\s+(\w+)")
RE_IMPORT_ORD = re.compile(r"mod ord #\s*=\s*([0-9A-F]+)\s+import ord #\s*=\s*([0-9A-F]+)")
RE_IMPORT_NAME = re.compile(r"mod ord #\s*=\s*([0-9A-F]+)\s+proc name offset")


def run_wdump(exe: Path) -> str:
    """Ejecuta wdump sobre el ejecutable y devuelve su salida."""
    return subprocess.run(
        ["wdump", "-q", "-f", "-p", str(exe)], check=True, capture_output=True, text=True
    ).stdout


def section(text: str, title: str) -> list[str]:
    """Devuelve las líneas de una tabla de wdump, sin título ni subrayado."""
    lines = text.splitlines()
    for i, line in enumerate(lines):
        if line.strip() == title:
            body = []
            for line in lines[i + 2:]:
                if not line.strip():
                    break
                body.append(line.strip())
            return body
    return []


def page_kind(label: str) -> str:
    """Normaliza la etiqueta de página de wdump (a veces la imprime dos veces)."""
    for kind in PAGE_KINDS:
        if label.startswith(kind):
            return kind
    raise SystemExit(f"lxdump: tipo de página desconocido en wdump: {label!r}")


def dump(exe: Path) -> list[str]:
    text = run_wdump(exe)
    if "Fixup Record Table" not in text:
        raise SystemExit(f"lxdump: wdump no reconoce {exe} como LX")

    modules = section(text, "Import Module Name Table")

    pages = Counter()
    imports = set()
    for line in text.splitlines():
        m = RE_PAGE.match(line)
        if m:
            pages[page_kind(m.group(2))] += 1
            continue
        if RE_IMPORT_NAME.search(line):
            raise SystemExit("lxdump: importación por nombre; wdump no da el nombre y "
                             "el volcado propio aún no existe")
        m = RE_IMPORT_ORD.search(line)
        if m:
            index = int(m.group(1), 16)
            if not 1 <= index <= len(modules):
                raise SystemExit(f"lxdump: índice de módulo fuera de rango: {index}")
            imports.add((modules[index - 1], int(m.group(2), 16)))

    if not pages:
        raise SystemExit("lxdump: wdump no listó páginas")
    methods = sorted({METHOD[k] for k in pages if k not in UNCOMPRESSED})
    out = [
        f"# {exe.name}: importaciones (MÓDULO.ordinal), volcadas con wdump -f -p",
        "# páginas: " + ", ".join(f"{k}={pages[k]}" for k in PAGE_KINDS if pages[k]),
        "# compresión: " + (", ".join(methods) if methods else "ninguna"),
    ]
    out += [f"{mod}.{ordinal}" for mod, ordinal in sorted(imports)]
    return out


def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("uso: lxdump.py ARCHIVO.EXE")
    print("\n".join(dump(Path(sys.argv[1]))))


if __name__ == "__main__":
    main()
