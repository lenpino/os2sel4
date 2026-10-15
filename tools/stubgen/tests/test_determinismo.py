"""Prueba de R8 (S2): dos ejecuciones de stubgen sobre las mismas entradas producen
salidas idénticas byte a byte. Usa la IDL de ejemplo de test/host/ejemplo/
(enmienda S8), que no depende de idl/ ni de api/."""

import filecmp
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[3]
STUBGEN = RAIZ / "tools" / "stubgen" / "stubgen.py"
EJEMPLO = RAIZ / "test" / "host" / "ejemplo"


def archivos(raiz):
    return sorted(str(p.relative_to(raiz)) for p in Path(raiz).rglob("*") if p.is_file())


class Determinismo(unittest.TestCase):
    def test_dos_ejecuciones_identicas(self):
        with tempfile.TemporaryDirectory() as tmp:
            salidas = [Path(tmp, "a"), Path(tmp, "b")]
            for out in salidas:
                subprocess.run(
                    [sys.executable, str(STUBGEN), "--idl", str(EJEMPLO / "idl"), "--api", str(EJEMPLO / "api"),
                     "--out", str(out)],
                    check=True,
                    cwd=RAIZ,
                )
            a, b = archivos(salidas[0]), archivos(salidas[1])
            self.assertTrue(a)
            self.assertEqual(a, b)
            _, distintos, errores = filecmp.cmpfiles(salidas[0], salidas[1], a, shallow=False)
            self.assertEqual((distintos, errores), ([], []))

    def test_salida_no_depende_del_directorio(self):
        # Se ejecuta con rutas relativas desde otro directorio: mismo resultado.
        with tempfile.TemporaryDirectory() as tmp:
            uno, dos = Path(tmp, "uno"), Path(tmp, "dos")
            subprocess.run([sys.executable, str(STUBGEN), "--idl", "idl", "--api", "api", "--out", str(uno)],
                           check=True, cwd=EJEMPLO)
            subprocess.run([sys.executable, str(STUBGEN), "--idl", str(EJEMPLO / "idl"), "--api",
                            str(EJEMPLO / "api"), "--servers", str(EJEMPLO / "idl" / "servers.toml"),
                            "--out", str(dos)], check=True, cwd=tmp)
            nombres = archivos(uno)
            _, distintos, errores = filecmp.cmpfiles(uno, dos, nombres, shallow=False)
            self.assertEqual((distintos, errores), ([], []))


if __name__ == "__main__":
    unittest.main()
