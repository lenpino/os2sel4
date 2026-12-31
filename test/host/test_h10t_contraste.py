"""Host tests of the checks of scripts/h10t.py (Spec H10, H10e, section 4;
D-350). They run without an image:

  - S1: SH.TXT of R1 with only the changes of VER and E1 passes; with the
    version 0.1, or another version of OS/2, it fails; with the date of
    ArcaOS it fails; the lines of sh.w and sh.r interleaved in another order
    pass (E2), but not a change of order inside one process; the values of
    E3 inside their limits pass, outside them they fail; a changed line, a
    missing line and an extra line fail;
  - S2 to S5: the expected transcripts against themselves pass; a changed
    line, a missing line and an extra line fail;
  - ECO.TXT: one changed byte fails.
"""

import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
ORACULO = RAIZ / "docs" / "investigacion" / "h10" / "2026-12-17-r1" / "arcaos" / "salida" / "SH.TXT"
ESPERADO = RAIZ / "test" / "h10t" / "esperado"
SAL_ARCAOS = "2026-12-17 20:27          20 SAL.TXT"
SAL_OS2SEL4 = "1980-01-01 00:00          20 SAL.TXT"
VER_01 = "H10SH 0.1 (os2sel4 H10 R1), OS/2 version 20.45"
VER_02 = "H10SH 0.2 (os2sel4), OS/2 version 20.45"


def lineas(b):
    return b.decode("latin-1").split("\r\n")[:-1]


def unir(t):
    return "".join(x + "\r\n" for x in t).encode("latin-1")


class Contraste(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.oraculo = lineas(ORACULO.read_bytes())
        self.bueno = [{SAL_ARCAOS: SAL_OS2SEL4, VER_01: VER_02}.get(x, x) for x in self.oraculo]

    def correr(self, *args):
        return subprocess.run([sys.executable, "-I", str(RAIZ / "scripts" / "h10t.py"), *args],
                              capture_output=True, text=True, check=False)

    def s1(self, t):
        f = self.tmp / "SH.TXT"
        f.write_bytes(unir(t) if isinstance(t, list) else t)
        return self.correr("s1", str(f))

    def texto(self, obtenido, esperado):
        f = self.tmp / "obtenido.txt"
        f.write_bytes(obtenido)
        return self.correr("transcripcion", str(f), str(esperado))

    def test_s1_e1(self):
        self.assertIn(SAL_ARCAOS, self.oraculo)
        p = self.s1(self.bueno)
        self.assertEqual(p.returncode, 0, p.stdout)
        self.assertIn("ok     S1: 104 líneas, iguales a SH.TXT de R1 salvo VER, E1, E2 y E3", p.stdout)
        p = self.s1(self.oraculo)
        self.assertEqual(p.returncode, 1, p.stdout)
        self.assertIn("FALLA  S1 E1:", p.stdout)

    def test_s1_ver(self):
        self.assertIn(VER_01, self.oraculo)
        for malo in (VER_01, VER_02.replace("20.45", "20.40")):
            p = self.s1([malo if x == VER_02 else x for x in self.bueno])
            self.assertEqual(p.returncode, 1, p.stdout)
            self.assertIn("FALLA  S1 VER:", p.stdout)

    def bloque(self):
        i = self.bueno.index("[C:\\H10R1]H10KID w sh.w 3000 | H10KID r sh.r")
        return i + 1, i + 9

    def test_s1_e2(self):
        a, b = self.bloque()
        w, r = self.bueno[a:a + 3], self.bueno[a + 3:b]
        mezcla = [r[0], w[0], r[1], w[1], w[2], r[2], r[3], r[4]]
        p = self.s1(self.bueno[:a] + mezcla + self.bueno[b:])
        self.assertEqual(p.returncode, 0, p.stdout)
        cambiado = [w[1], w[0], w[2]] + r
        p = self.s1(self.bueno[:a] + cambiado + self.bueno[b:])
        self.assertEqual(p.returncode, 1, p.stdout)
        self.assertIn("FALLA  S1 E2: sh.w", p.stdout)

    def test_s1_e3(self):
        t = [x.replace("reader_reads=2", "reader_reads=7").replace("reader_max=3000", "reader_max=1000")
             if x.startswith("S0 H10KID.sh.r ") else x for x in self.bueno]
        p = self.s1(t)
        self.assertEqual(p.returncode, 0, p.stdout)
        for viejo, nuevo in (("reader_reads=2", "reader_reads=1"), ("reader_max=3000", "reader_max=3001"),
                             ("reader_max=3000", "reader_max=0"), ("reader_bytes=3000", "reader_bytes=2999"),
                             ("reader_last_rc=0", "reader_last_rc=109")):
            t = [x.replace(viejo, nuevo) if x.startswith("S0 H10KID.sh.r ") else x for x in self.bueno]
            p = self.s1(t)
            self.assertEqual(p.returncode, 1, (nuevo, p.stdout))
            self.assertIn("FALLA  S1 E3:", p.stdout)

    def test_s1_linea_cambiada_falta_sobra(self):
        i = self.bueno.index("[C:\\H10R1]ECHO hello from H10SH")
        cambiada = self.bueno[:i + 1] + ["hello from H10SH!"] + self.bueno[i + 2:]
        p = self.s1(cambiada)
        self.assertEqual(p.returncode, 1, p.stdout)
        self.assertIn(f"FALLA  S1: línea {i + 2}: «hello from H10SH!»", p.stdout)
        p = self.s1(self.bueno[:i + 1] + self.bueno[i + 2:])
        self.assertEqual(p.returncode, 1, p.stdout)
        p = self.s1(self.bueno[:i + 1] + ["hello from H10SH"] + self.bueno[i + 1:])
        self.assertEqual(p.returncode, 1, p.stdout)
        p = self.s1(self.bueno[:-1])
        self.assertEqual(p.returncode, 1, p.stdout)
        self.assertIn("FALLA  S1: faltan 1 líneas", p.stdout)
        p = self.s1(self.bueno + ["[C:\\H10R1]"])
        self.assertEqual(p.returncode, 1, p.stdout)
        self.assertIn("FALLA  S1: sobran 1 líneas", p.stdout)
        p = self.s1(unir(self.bueno).replace(b"\r\n", b"\n", 1))
        self.assertEqual(p.returncode, 1, p.stdout)

    def test_transcripciones(self):
        for nombre in ("SH2.TXT", "SH3.TXT", "SH4.TXT", "SH5.TXT"):
            esperado = ESPERADO / nombre
            t = lineas(esperado.read_bytes())
            p = self.texto(esperado.read_bytes(), esperado)
            self.assertEqual(p.returncode, 0, p.stdout)
            p = self.texto(unir(t[:5] + [t[5] + " "] + t[6:]), esperado)
            self.assertEqual(p.returncode, 1, p.stdout)
            self.assertIn("FALLA  obtenido.txt: línea 6:", p.stdout)
            p = self.texto(unir(t[:5] + t[6:]), esperado)
            self.assertEqual(p.returncode, 1, p.stdout)
            p = self.texto(unir(t + ["[C:\\H10R1]"]), esperado)
            self.assertEqual(p.returncode, 1, p.stdout)
            self.assertIn("se esperaba «(no hay)»", p.stdout)

    def test_cb(self):
        """The cases of ArcaOS pass without the free units; a changed, missing or added line fails."""
        arcaos = RAIZ / "docs/investigacion/h10sh/2026-12-30-r3/arcaos/salida/CB1.TXT"
        good = [x.replace("H10CB", "H10T") for x in arcaos.read_text().splitlines() if " free_" not in x]
        cases = [i for i, x in enumerate(good) if re.match(r"S0 H10T\.[sr]\.", x)]
        self.assertEqual(len(cases), 24)

        def run(lines):
            f = self.tmp / "lines.txt"
            f.write_text("\n".join(lines) + "\n")
            return self.correr("cb", str(f))

        self.assertEqual(run(good).returncode, 0, run(good).stdout)
        for i in cases:
            self.assertEqual(run(good[:i] + [good[i] + "1"] + good[i + 1:]).returncode, 1)
        self.assertEqual(run(good[:cases[3]] + good[cases[3] + 1:]).returncode, 1)
        self.assertEqual(run(good + [good[cases[-1]]]).returncode, 1)
        self.assertEqual(run([]).returncode, 1)
        old = [x.replace("s.1 create_rc=82", "s.1 create_rc=112") for x in good]
        self.assertIn("ArcaOS da «s.1 create_rc=82»", run(old).stdout)

    def test_eco_un_byte(self):
        esperado = ESPERADO / "ECO.TXT"
        datos = bytearray(esperado.read_bytes())
        p = self.texto(bytes(datos), esperado)
        self.assertEqual(p.returncode, 0, p.stdout)
        for k in (0, 30, len(datos) - 1):
            cambiado = bytearray(datos)
            cambiado[k] ^= 0x01
            p = self.texto(bytes(cambiado), esperado)
            self.assertEqual(p.returncode, 1, (k, p.stdout))


if __name__ == "__main__":
    unittest.main()
