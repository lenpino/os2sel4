"""Host tests of scripts/h9c.py (Spec H9, «H9c», R3): the disks W and X, the
expected values of disk W and X, and the rules of the contrast with the
ArcaOS oracle. The inputs are synthetic: manifests built from the oracle of
H9c R1 and from the expected values, and changed one field at a time."""

import hashlib
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(RAIZ / "scripts"))
import h9c  # noqa: E402

ORACULO = RAIZ / "docs/investigacion/h9/2026-12-13-h9c-r1"


def correr(*args):
    return subprocess.run([sys.executable, "-I", str(RAIZ / "scripts" / "h9c.py"), *map(str, args)],
                          capture_output=True, text=True, check=False)


def linea_w(i, d):
    return f'H9CR3 {i} name="E:\\x5CX.TXT" ' + " ".join(f"{k}={v}" for k, v in d.items())


class Discos(unittest.TestCase):
    def test_w_y_x(self):
        with tempfile.TemporaryDirectory() as d:
            w, x = Path(d) / "w.img", Path(d) / "x.img"
            self.assertEqual(correr("disco", "w", RAIZ / "test/fixtures/h9/plantilla", w).returncode, 0)
            self.assertEqual(correr("disco", "x", RAIZ / "test/fixtures/h9/plantilla", x).returncode, 0)
            v = h9c.h9a.Volumen(w.read_bytes())
            libres = sum(1 for c in range(2, v.clusters + 2) if v.entrada(c) == 0)
            self.assertEqual(libres, h9c.LIBRES_W)
            self.assertTrue(v.fats_iguales)
            v = h9c.h9a.Volumen(x.read_bytes())
            (e,) = [e for e in v.raiz() if e[1] == "CORRUPTO.TXT"]
            self.assertEqual(e[3], 40)
            self.assertEqual(len(v.cadena(e[2])), 3)


class EsperadoW(unittest.TestCase):
    def manifiesto(self, d, cambio=None):
        lineas = ["H9CR3 inicio modo=W"]
        for i, e in h9c.esperado_w().items():
            e = dict(e)
            if cambio and cambio[0] == i:
                e[cambio[1]] = cambio[2]
            lineas.append(linea_w(i, e))
        lineas.append("H9CR3 w.llenar creados=3 ultimo=112")
        lineas.append(f"H9CR3 fin lineas={len(lineas) + 1}")
        ruta = Path(d) / "com1.log"
        ruta.write_text("\r\n".join(lineas) + "\r\n", encoding="latin-1")
        return ruta

    def test_w(self):
        with tempfile.TemporaryDirectory() as d:
            self.assertEqual(correr("w", self.manifiesto(d)).returncode, 0)
            # pcbActual written with 112, or 0 instead of the sentinel with 29: a failure.
            for cambio in (("w.tarde", "pcb", "0x00000000"), ("w.falla", "pcb", "0x00000000"),
                           ("w.no_cabe", "write", "112"), ("w.tarde", "pos", "40000")):
                with self.subTest(cambio):
                    r = correr("w", self.manifiesto(d, cambio))
                    self.assertEqual(r.returncode, 1, r.stdout)
                    self.assertIn(cambio[0], r.stdout)

    def test_x(self):
        contenido = b"os2sel4 H9c R3: CORRUPTO.TXT, 3 clusters\r\n"[:40]
        base = {"open": "0", "asked": "100", "write": "26", "pcb": "0xEEEEEEEE", "seek": "0", "pos": "0",
                "close": "0", "read": "0", "size": "40", "sha256": hashlib.sha256(contenido).hexdigest()}
        with tempfile.TemporaryDirectory() as d:
            for cambio, rc in ((None, 0), (("pcb", "0x00000000"), 1), (("write", "29"), 1)):
                e = dict(base)
                if cambio:
                    e[cambio[0]] = cambio[1]
                ruta = Path(d) / "com1.log"
                ruta.write_text("H9CR3 inicio modo=X\n" + linea_w("x.corrupta", e) + "\nH9CR3 fin lineas=3\n")
                with self.subTest(cambio):
                    self.assertEqual(correr("x", ruta).returncode, rc)


class Framing(unittest.TestCase):
    """BUG-024: the two cases of the card, on a synthetic disk X manifest. A
    manifest without «inicio» (its count adjusted) and one with its last case
    after «fin» (the count unchanged) fail; the control passes."""

    def test_inicio_first_and_fin_last(self):
        contenido = b"os2sel4 H9c R3: CORRUPTO.TXT, 3 clusters\r\n"[:40]
        caso = linea_w("x.corrupta", {"open": "0", "asked": "100", "write": "26", "pcb": "0xEEEEEEEE",
                                      "seek": "0", "pos": "0", "close": "0", "read": "0", "size": "40",
                                      "sha256": hashlib.sha256(contenido).hexdigest()})
        cases = (
            ("control", ["H9CR3 inicio modo=X", caso, "H9CR3 fin lineas=3"], 0),
            ("without inicio", [caso, "H9CR3 fin lineas=2"], 1),
            ("case after fin", ["H9CR3 inicio modo=X", "H9CR3 fin lineas=3", caso], 1),
        )
        with tempfile.TemporaryDirectory() as d:
            ruta = Path(d) / "com1.log"
            for name, lineas, rc in cases:
                with self.subTest(name):
                    ruta.write_text("\n".join(lineas) + "\n", encoding="latin-1")
                    r = correr("x", ruta)
                    self.assertEqual(r.returncode, rc, r.stdout)
                    if rc:
                        self.assertIn("FALLA", r.stdout)


class Contraste(unittest.TestCase):
    """The oracle itself is not what os2sel4 must give (D-334, 6), so «os2» on
    the oracle fails; with the replacement of NOMBRE-L.TXT refused, it passes."""

    def os2sel4(self, d, origen, quitar=None):
        texto = (ORACULO / origen).read_text(encoding="latin-1")
        lineas = []
        for l in texto.splitlines():
            if quitar and f" {quitar} " in l:
                continue
            if " e.reemplazo_nombre_l " in l:
                l = (l.replace("open=0 action=0x00000003", "open=5 action=0xEEEEEEEE")
                     .replace("writes=1 write=0 written=30", "writes=0 write=- written=0")
                     .replace("close=0 expected=30", "close=- expected=0")
                     .replace("5398ef2ed3a9726476ce969d48e79686c634303630608d1aee364477fbb43039",
                              "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"))
            if " e.lectura_nombre_l " in l or " v.nombre_l " in l:
                l = (l.replace("size=30", "size=42")
                     .replace("5398ef2ed3a9726476ce969d48e79686c634303630608d1aee364477fbb43039",
                              h9c.NOMBRE_L_PLANTILLA))
            lineas.append(l)
        if quitar:
            lineas[-1] = f"H9C fin lineas={len(lineas)}"
        lineas.append("H9CR3 hijo exec=0 terminate=0 result=0")
        ruta = Path(d) / origen
        ruta.write_text("\n".join(lineas) + "\n", encoding="latin-1")
        return ruta

    def test_os2(self):
        r = correr("os2", "--arranque1", ORACULO / "H9C-AF.TXT", "--arranque2", ORACULO / "H9C-V.TXT")
        self.assertEqual(r.returncode, 1)
        with tempfile.TemporaryDirectory() as d:
            uno, dos = self.os2sel4(d, "H9C-AF.TXT"), self.os2sel4(d, "H9C-V.TXT")
            r = correr("os2", "--arranque1", uno, "--arranque2", dos)
            self.assertEqual(r.returncode, 0, r.stdout)
            # A case missing in boot 2 is a failure, even with a consistent «fin».
            dos = self.os2sel4(d, "H9C-V.TXT", quitar="v.h9ca")
            r = correr("os2", "--arranque1", uno, "--arranque2", dos)
            self.assertEqual(r.returncode, 1, r.stdout)
            self.assertIn("v.h9ca", r.stdout)


if __name__ == "__main__":
    unittest.main()
