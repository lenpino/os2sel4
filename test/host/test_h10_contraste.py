"""Host tests of the checks of scripts/h10.py (Spec H10, H10e, section 5, and
the precisions of round e2; D-350). They run without the VM and without the
binaries of the guest (the disk is built with stand-in bytes):

  - the sequence of test/h10/imagen/secuencia.txt: it ends in EXIT, it
    never chains two internal commands, and every key has a translation on
    the US keyboard (> | : and upper case letters go with Shift);
  - the image: the disk with the expected files of the session passes; one
    changed byte, a missing file, an extra file, a changed file of the disk
    and a finding of the host checker (a cluster marked as used in both
    FATs and owned by no file) fail;
  - COM2: H10SH.EXE ended with 0 and nothing started after it passes; a
    code other than 0, a missing end, and a process started after the end
    fail.
"""

import contextlib
import io
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(RAIZ / "scripts"))
import h9a_plantilla as h9a  # noqa: E402
import h9c  # noqa: E402
import h10  # noqa: E402
import h10b  # noqa: E402
import h10t  # noqa: E402

COM2_BUENO = (
    "os2: exec H10SH.EXE pid=1 hmod=1\n"
    "os2: execpgm /disk/H10KID.EXE pid=2 padre=1 modo=2\n"
    "os2: fin pid=2 motivo=exit codigo=7\n"
    "os2: fin pid=1 motivo=exit codigo=0\n"
    "proc: fin motivo=0 codigo=0\n"
)


def compilar_comprobador(destino):
    cc = shutil.which("cc") or shutil.which("gcc")
    if cc is None:
        raise unittest.SkipTest("sin compilador de C")
    subprocess.run([cc, "-std=c11", "-O2", "-o", str(destino), str(RAIZ / "test/comprobador/principal.c"),
                    str(RAIZ / "test/comprobador/comprobador.c")], check=True)


class Secuencia(unittest.TestCase):
    def test_secuencia(self):
        pasos = h10.secuencia()
        self.assertEqual(pasos[-1][0], "exit")
        for n, teclas in pasos:
            self.assertTrue(h10.tokens(teclas))
        externos = [n for n, _ in pasos if n not in (0, "exit")]
        self.assertIn(2, externos)   # the pipe waits for two children

    def test_internos_seguidos(self):
        f = Path(tempfile.mkdtemp()) / "s.txt"
        f.write_text("0\tVER\n0\tCD\nexit\tEXIT\n")
        with self.assertRaises(ValueError):
            h10.secuencia(f)

    def test_teclado_us(self):
        shift, barra = h10.KEYSYM["shift"], ord("\\")
        self.assertEqual(h10.tokens("|"), [[shift, barra]])
        self.assertEqual(h10.tokens(">"), [[shift, ord(".")]])
        self.assertEqual(h10.tokens(":"), [[shift, ord(";")]])
        self.assertEqual(h10.tokens("E"), [[shift, ord("e")]])
        self.assertEqual(h10.tokens("\\"), [[barra]])
        with self.assertRaises(ValueError):
            h10.tokens("ñ")


class Imagen(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = Path(tempfile.mkdtemp())
        cls.comprobador = cls.tmp / "comprobador"
        compilar_comprobador(cls.comprobador)
        img, _ = h9a.leer_plantilla(h10.PLANTILLA)
        d = h10b.Disco(bytearray(img))
        with contextlib.redirect_stdout(io.StringIO()):
            for nombre, _, _ in h10.DISCO:
                d.archivo("", nombre, nombre.encode() * 40)
            h10.poner_ctrlc(d)
        cls.antes = bytes(d.img)

    def despues(self, cambiar=None, omitir=None, extra=None):
        d = h10b.Disco(bytearray(self.antes))
        with contextlib.redirect_stdout(io.StringIO()):
            for nombre in h10.SESION:
                if nombre == omitir:
                    continue
                datos = bytearray((h10.ESPERADO / nombre).read_bytes())
                if nombre == cambiar:
                    datos[len(datos) // 2] ^= 0x01
                d.archivo("", nombre, bytes(datos))
            if extra:
                d.archivo("", extra, b"x")
        return d.img

    def comprobar(self, img):
        ruta = self.tmp / "img"
        ruta.write_bytes(img)
        res = h10t.Res()
        with contextlib.redirect_stdout(io.StringIO()) as salida:
            h10.contrastar_imagen(res, bytes(img), self.antes, str(self.comprobador), ruta)
        return res.rc, salida.getvalue()

    def test_buena(self):
        rc, salida = self.comprobar(self.despues())
        self.assertEqual(rc, 0, salida)

    def test_un_byte(self):
        rc, salida = self.comprobar(self.despues(cambiar="P.TXT"))
        self.assertEqual(rc, 1, salida)
        self.assertIn("FALLA  E:\\P.TXT", salida)

    def test_falta(self):
        rc, salida = self.comprobar(self.despues(omitir="A.TXT"))
        self.assertEqual(rc, 1, salida)
        self.assertIn("FALLA  imagen: no está E:\\A.TXT", salida)

    def test_sobra(self):
        rc, salida = self.comprobar(self.despues(extra="OTRO.TXT"))
        self.assertEqual(rc, 1, salida)
        self.assertIn("OTRO.TXT", salida)

    def test_disco_cambiado(self):
        img = self.despues()
        v = h9a.Volumen(bytes(img))
        e = h10t.buscar(v, "HOLA.TXT")
        c = int.from_bytes(e[26:28], "little")
        img[v.lba_cluster(c) * h9a.SECTOR] ^= 0x01
        rc, salida = self.comprobar(img)
        self.assertEqual(rc, 1, salida)
        self.assertIn("FALLA  imagen: E:\\HOLA.TXT cambió", salida)

    def test_ctrlc_cambiado(self):
        img = self.despues()
        v = h9a.Volumen(bytes(img))
        e = h10t.buscar(v, "CTRLC\\UNO")
        o = v.lba_cluster(int.from_bytes(e[26:28], "little")) * h9a.SECTOR
        img[o + 64] = 0xE5   # F0.TXT, the first entry after «.» and «..»
        rc, salida = self.comprobar(img)
        self.assertEqual(rc, 1, salida)
        self.assertIn("FALLA  imagen: E:\\CTRLC\\UNO\\F0.TXT cambió o falta", salida)

    def test_hallazgo_del_comprobador(self):
        img = self.despues()
        v = h9a.Volumen(bytes(img))
        libre = next(c for c in range(2, v.clusters + 2) if v.entrada(c) == 0)
        h9c.poner_fat(img, v, libre, 0xFFFF)
        rc, salida = self.comprobar(img)
        self.assertEqual(rc, 1, salida)
        self.assertIn("FALLA  comprobador del anfitrión: rc=", salida)
        self.assertIn("ok     FAT1 igual a FAT2", salida)


class Com2(unittest.TestCase):
    def comprobar(self, texto):
        res = h10t.Res()
        with contextlib.redirect_stdout(io.StringIO()) as salida:
            h10.contrastar_com2(res, texto)
        return res.rc, salida.getvalue()

    def test_bueno(self):
        rc, salida = self.comprobar(COM2_BUENO)
        self.assertEqual(rc, 0, salida)

    def test_codigo(self):
        rc, salida = self.comprobar(COM2_BUENO.replace("pid=1 motivo=exit codigo=0", "pid=1 motivo=exit codigo=1"))
        self.assertEqual(rc, 1, salida)

    def test_sin_fin(self):
        rc, salida = self.comprobar(COM2_BUENO.replace("os2: fin pid=1 motivo=exit codigo=0\n", ""))
        self.assertEqual(rc, 1, salida)

    def test_proceso_despues(self):
        rc, salida = self.comprobar(COM2_BUENO + "os2: exec H10SH.EXE pid=3 hmod=1\n")
        self.assertEqual(rc, 1, salida)
        self.assertIn("un proceso empezó después", salida)


if __name__ == "__main__":
    unittest.main()
