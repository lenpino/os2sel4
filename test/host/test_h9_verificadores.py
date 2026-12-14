"""Regression tests of the host verifiers of H9a and H9b (maintenance after
H9b; BUG-018 and BUG-020 of docs/revision-bugs/h9a-h9b-2026-12-13.md). The
cases follow the directed checks of test/review/h9_validacion.py, on edited
copies of tracked evidence:

  BUG-018  scripts/h9a.py serial fails when the line «H9A arranque=» of a
           boot has no run identifier; scripts/h9a.py imagen refuses an
           empty or malformed --id; scripts/test-h9a.sh fails on an empty
           identifier in either boot and always passes --id.
  BUG-020  scripts/h9b_contrastar.py fails when a case id repeats in a
           manifest, in each command that reads one (os2, nativo, todos),
           also when the repeated line is identical or the second one is
           the right one.

The H9a logs are those of the closing run of H9a R3 in A
(docs/investigacion/h9/2026-12-11-h9a-r3/A/); the H9b manifests are those
of the closing run of H9b R3 (docs/investigacion/h9/2026-12-12-h9b-r3/)."""

import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
H9 = RAIZ / "docs" / "investigacion" / "h9"
H9A = H9 / "2026-12-11-h9a-r3" / "A"
H9B = H9 / "2026-12-12-h9b-r3"


def correr(guion, *args):
    return subprocess.run([sys.executable, "-I", str(RAIZ / "scripts" / guion), *map(str, args)],
                          capture_output=True, text=True, check=False)


class Bug018(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())

    def sin_id(self, arranque):
        origen = H9A / f"serial-{arranque}.log"
        texto, n = re.subn(r"^(H9A arranque=\d+) id=0x[0-9a-fA-F]+ ", r"\1 ", origen.read_text(), flags=re.M)
        self.assertEqual(n, 1)
        destino = self.tmp / origen.name
        destino.write_text(texto)
        return origen, destino

    def test_serial_exige_el_identificador(self):
        for arranque in (1, 2):
            origen, editado = self.sin_id(arranque)
            control = correr("h9a.py", "serial", origen, arranque)
            self.assertEqual(control.returncode, 0, control.stdout)
            self.assertRegex(control.stdout, r"(?m)^id=0x[0-9a-f]+$")
            r = correr("h9a.py", "serial", editado, arranque)
            self.assertEqual(r.returncode, 1, r.stdout)
            self.assertRegex(r.stdout, r"(?m)^FALLA  identificador de la corrida")
            self.assertNotRegex(r.stdout, r"(?m)^id=")

    def test_imagen_rechaza_un_id_vacio(self):
        for ident in ("", "0x", "36ec6128da0f", "0xZZ"):
            r = correr("h9a.py", "imagen", self.tmp, self.tmp / "no-existe.img", "--id", ident)
            self.assertEqual(r.returncode, 1, (ident, r.stdout, r.stderr))
            self.assertIn("FALLA  identificador de la corrida inválido", r.stdout)
            self.assertNotIn("Traceback", r.stderr)

    def test_envoltorio_falla_sin_identificador_y_siempre_pasa_id(self):
        # test-h9a.sh needs a VM; its rule is checked on the text.
        texto = (RAIZ / "scripts" / "test-h9a.sh").read_text()
        self.assertIn('if [ -z "$ID_N" ]; then', texto)
        self.assertIn('ARGS=(--id "$ID")', texto)
        self.assertNotIn('[ -n "$ID" ] && ARGS+=(--id "$ID")', texto)


class Bug020(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())

    def editar(self, origen, prefijo, caso, cambio):
        """A copy of the manifest of origen where the line of caso is replaced by
        cambio(line) (a list of lines); the line «fin» is renumbered."""
        lineas = origen.read_text(encoding="latin-1").splitlines()
        salida, cuenta = [], 0
        for linea in lineas:
            if linea.startswith(f"{prefijo} {caso} "):
                nuevas = cambio(linea)
            else:
                nuevas = [linea]
            for n in nuevas:
                if n.startswith(prefijo + " ") and not n.startswith(f"{prefijo} fin ") and \
                        not n.startswith(f"{prefijo} OK") and not n.startswith(f"{prefijo} FALLA"):
                    cuenta += 1
                salida.append(n)
        salida = [f"{prefijo} fin lineas={cuenta + 1}" if l.startswith(f"{prefijo} fin lineas=") else l
                  for l in salida]
        destino = self.tmp / f"{origen.parent.name}-{origen.name}"
        destino.write_text("\n".join(salida) + "\n", encoding="latin-1")
        return destino

    @staticmethod
    def hash_malo(linea):
        return re.sub(r"sha256=[0-9a-f]{64}", "sha256=" + "0" * 64, linea)

    def test_os2(self):
        origen = H9B / "h9b-B" / "com1.log"
        caso = "1.h9a.512"
        self.assertEqual(correr("h9b_contrastar.py", "--solo-lectura", "os2", origen).returncode, 0)
        solo = self.editar(origen, "H9B", caso, lambda l: [self.hash_malo(l)])
        self.assertEqual(correr("h9b_contrastar.py", "--solo-lectura", "os2", solo).returncode, 1)
        for nombre, cambio in (("malo y bueno", lambda l: [self.hash_malo(l), l]),
                               ("bueno y malo", lambda l: [l, self.hash_malo(l)]),
                               ("idénticos", lambda l: [l, l])):
            with self.subTest(nombre):
                r = correr("h9b_contrastar.py", "--solo-lectura", "os2", self.editar(origen, "H9B", caso, cambio))
                self.assertEqual(r.returncode, 1, r.stdout)
                self.assertIn(f"el caso {caso} aparece 2 veces", r.stdout)

    def test_nativo(self):
        origen = H9B / "h9bn-A" / "serial.log"
        self.assertEqual(correr("h9b_contrastar.py", "--solo-lectura", "nativo", origen).returncode, 0)
        r = correr("h9b_contrastar.py", "--solo-lectura", "nativo",
                   self.editar(origen, "H9BN", "3.falta", lambda l: [l.replace("open=NOT_FOUND", "open=OK"), l]))
        self.assertEqual(r.returncode, 1, r.stdout)
        self.assertIn("el caso 3.falta aparece 2 veces", r.stdout)

    def test_todos(self):
        os2 = H9B / "h9b-B" / "com1.log"
        na = H9B / "h9bn-A" / "serial.log"
        nb = H9B / "h9bn-B" / "serial.log"
        control = correr("h9b_contrastar.py", "--solo-lectura", "todos", "--os2-b", os2, "--nativo-a", na, "--nativo-b", nb)
        self.assertEqual(control.returncode, 0, control.stdout)
        doble = self.editar(nb, "H9BN", "4.ea_data_sf", lambda l: [self.hash_malo(l), l])
        r = correr("h9b_contrastar.py", "--solo-lectura", "todos", "--os2-b", os2, "--nativo-a", na, "--nativo-b", doble)
        self.assertEqual(r.returncode, 1, r.stdout)
        self.assertIn("nativo B: el caso 4.ea_data_sf aparece 2 veces", r.stdout)


if __name__ == "__main__":
    unittest.main()
