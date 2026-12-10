"""Tests of the H9a template (Spec H9, H9a, «Plantilla»; D-329, D-330): the
versioned template of test/fixtures/h9/plantilla/ passes every check of
scripts/h9a_plantilla.py, its reconstruction is deterministic, and each
mutation (boot code in sector 0 or in the boot sector of the partition, a
non-zero sector outside the known zones, a non-zero authorized sector, a
changed known file, a wrong SHA-256) is detected by the check it targets."""

import hashlib
import importlib.util
import shutil
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
PLANTILLA = RAIZ / "test" / "fixtures" / "h9" / "plantilla"
CONOCIDOS = RAIZ / "test" / "fixtures" / "h9" / "conocidos"

spec = importlib.util.spec_from_file_location("h9a_plantilla", RAIZ / "scripts" / "h9a_plantilla.py")
hp = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hp)
S = hp.SECTOR


def escribir(img, d):
    """Writes img as a template in d, with its own SHA-256 and the
    authorized sectors of the versioned template."""
    usados = [i for i in range(len(img) // S) if any(img[i * S:(i + 1) * S])]
    (d / "sectores.bin").write_bytes(b"".join(img[i * S:(i + 1) * S] for i in usados))
    lineas = [f"sectores {len(img) // S}"] + [f"{a} {n}" for a, n in hp.rangos(usados)]
    (d / "indice.txt").write_text("\n".join(lineas) + "\n")
    (d / "sha256.txt").write_text(hashlib.sha256(img).hexdigest() + "\n")
    shutil.copy(PLANTILLA / "autorizados.txt", d / "autorizados.txt")


class Plantilla(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.img, _ = hp.leer_plantilla(PLANTILLA)

    def tearDown(self):
        shutil.rmtree(self.tmp)

    def fallos(self, img):
        escribir(bytes(img), self.tmp)
        return [m for bien, m in hp.comprobaciones(self.tmp, CONOCIDOS) if not bien]

    def test_plantilla_versionada(self):
        res = hp.comprobaciones(PLANTILLA, CONOCIDOS)
        self.assertEqual([m for bien, m in res if not bien], [])
        self.assertGreaterEqual(len(res), 20)

    def test_reconstruccion_determinista(self):
        a = self.tmp / "a.img"
        b = self.tmp / "b.img"
        self.assertEqual(hp.reconstruir(PLANTILLA, a), 0)
        self.assertEqual(hp.reconstruir(PLANTILLA, b), 0)
        self.assertEqual(a.read_bytes(), b.read_bytes())

    def test_sha256_distinto(self):
        escribir(self.img, self.tmp)
        (self.tmp / "sha256.txt").write_text("0" * 64 + "\n")
        res = [m for bien, m in hp.comprobaciones(self.tmp, CONOCIDOS) if not bien]
        self.assertEqual(len(res), 1)
        self.assertIn("SHA-256 registrado", res[0])
        self.assertEqual(hp.reconstruir(self.tmp, self.tmp / "x.img"), 1)

    def test_codigo_en_sector_0(self):
        img = bytearray(self.img)
        img[100] = 0xFA
        f = self.fallos(img)
        self.assertEqual(len(f), 1)
        self.assertIn("sector 0", f[0])

    def test_codigo_en_sector_de_arranque(self):
        img = bytearray(self.img)
        v = hp.Volumen(self.img)
        img[v.p_lba * S + 0x100] = 0xFA
        f = self.fallos(img)
        self.assertEqual(len(f), 1)
        self.assertIn("sector de arranque", f[0])

    def test_sector_fuera_de_zona(self):
        img = bytearray(self.img)
        img[10000 * S + 7] = 1
        f = self.fallos(img)
        self.assertEqual(len(f), 1)
        self.assertIn("zona conocida", f[0])

    def test_autorizado_no_cero(self):
        lba, n = hp.leer_autorizados(PLANTILLA)["absoluto"]
        img = bytearray(self.img)
        img[(lba + n - 1) * S] = 1
        f = self.fallos(img)
        # Outside every known zone and non-zero: both checks see it.
        self.assertEqual(len(f), 2)
        self.assertTrue(any("contenido cero" in m for m in f))

    def test_archivo_conocido_alterado(self):
        v = hp.Volumen(self.img)
        c = next(c for e, nombre, c, _ in v.raiz() if nombre == "VARIOS.TXT")
        img = bytearray(self.img)
        img[v.lba_cluster(v.cadena(c)[5]) * S + 3] ^= 0x20
        f = self.fallos(img)
        self.assertEqual(len(f), 1)
        self.assertIn("VARIOS.TXT", f[0])


if __name__ == "__main__":
    unittest.main()
