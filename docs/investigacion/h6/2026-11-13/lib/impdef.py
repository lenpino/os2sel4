# Extrae de la salida de dmpobj las importaciones (símbolo, módulo, ordinal o nombre).
import re, sys
lines = open(sys.argv[1], encoding='latin-1').read().splitlines()
out = []
for i, l in enumerate(lines):
    if 'DLL Import by' in l:
        kind = 'ordinal' if 'Ordinal' in l else 'nombre'
        m = re.match(r"\s*'([^']*)'\.'([^']*)'\s*(.*)$", lines[i+1])
        out.append((m.group(2), m.group(1), m.group(3).strip(), kind))
for mod, sym, ent, kind in sorted(set(out)):
    print(f"{mod}\t{sym}\t{ent}\t{kind}")
