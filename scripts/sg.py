#!/usr/bin/env python3
"""Disk of the contrast image sg (Spec SG; test/sg/image/README.md).

Usage: sg.py disco SALIDA

It writes the H9 template: the probes of SG.EXE make every directory and every
file, and give it its date and its attributes.
"""

import hashlib
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h9a_plantilla as h9a  # noqa: E402
import h10b  # noqa: E402
from sparse_image import write_image  # noqa: E402


def disco(salida):
    img, esperado = h9a.leer_plantilla(h10b.PLANTILLA)
    sha = hashlib.sha256(img).hexdigest()
    if sha != esperado:
        print("sg: la plantilla no tiene el SHA-256 registrado", file=sys.stderr)
        return 1
    write_image(salida, img)
    print(f"sg: {salida} sha256={sha}")
    return 0


if __name__ == "__main__":
    if len(sys.argv) != 3 or sys.argv[1] != "disco":
        print(__doc__, file=sys.stderr)
        sys.exit(2)
    sys.exit(disco(sys.argv[2]))
