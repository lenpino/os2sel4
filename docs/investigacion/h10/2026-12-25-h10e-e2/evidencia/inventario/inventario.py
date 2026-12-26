#!/usr/bin/env python3
"""The inventory of D-328 (2) for H10SH.EXE against the current api/ (Spec H10,
H10e, criterion 8; round e2, step 7). Reads the imports of the dump of
tools/lxdump, checks that the import ordinals of the fixup table of wdump are
the same set, and looks every import up in api/<dll>.toml. Prints one line per
import and exits with 1 if an import is absent from api/ or provisional.

Usage: inventario.py LXDUMP WDUMP API_DIR
"""
import re
import sys
import tomllib
from pathlib import Path

lx, wd, api = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
imports = [(m.group(1), int(m.group(2))) for m in re.finditer(r"^import (\w+)\.(\d+)$", lx.read_text(), re.M)]
w = {int(x, 16) for x in re.findall(r"import ord #\s+=\s+([0-9A-F]+)", wd.read_text())}
rc = 0
if w != {o for _, o in imports}:
    print(f"FALLA  wdump y lxdump difieren: solo wdump {sorted(w - {o for _, o in imports})}, "
          f"solo lxdump {sorted({o for _, o in imports} - w)}")
    rc = 1
else:
    print(f"ok     wdump y lxdump dan las mismas {len(w)} importaciones")
tablas = {}
print("| Import | Name | Kind in api/ |")
print("| --- | --- | --- |")
for dll, o in imports:
    t = tablas.setdefault(dll, tomllib.loads((api / f"{dll.lower()}.toml").read_text()))
    e = next((x for x in t.get("export", []) if x.get("ordinal") == o), None)
    if e is None:
        print(f"| {dll}.{o} | (absent) | absent |")
        rc = 1
        continue
    kind = e.get("kind", "?")
    if kind == "provisional" or e.get("provisional"):
        rc = 1
    print(f"| {dll}.{o} | `{e.get('name', '?')}` | {kind}{' (provisional)' if e.get('provisional') else ''} |")
print(f"rc={rc}")
sys.exit(rc)
