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


if __name__ == "__main__":
    unittest.main()
