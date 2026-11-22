"""Tests of the stubgen changes of Spec H6, R2 (decision 5 of H6): the
provisional entries, exported by the guest DLL with a stub but not dispatched
by the monitor (D-23), the name of the DLL in the D-23 line, and the modules
without exports (decision 4). They run on the real idl/ and api/, changing one
thing per test."""

import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[3]

SALIDAS = ("guest/doscalls_stubs.asm", "guest/doscalls_exports.lnk", "guest/nls_stubs.asm",
           "guest/nls_exports.lnk", "monitor/gen_dispatch.c", "monitor/gen_dispatch.h",
           # Spec H6b, R6: the 16-bit maps.
           "guest/viocalls_stubs.asm", "guest/viocalls_exports.lnk", "guest/kbdcalls_stubs.asm")

PROVISIONAL = '''
[[export]]
ordinal = 5
name = "DosQueryCtryInfo"
kind = "provisional"
'''


def generar(*cambios):
    """Runs stubgen on a copy of idl/ and api/ with replacements; returns
    (code, stderr, {generated file: text}, [files of out/gen/guest])."""
    with tempfile.TemporaryDirectory() as tmp:
        for d in ("idl", "api"):
            shutil.copytree(RAIZ / d, Path(tmp, d))
        for archivo, viejo, nuevo in cambios:
            ruta = Path(tmp, archivo)
            texto = ruta.read_text()
            assert viejo in texto, "el cambio no se aplica"
            ruta.write_text(texto.replace(viejo, nuevo, 1))
        r = subprocess.run([sys.executable, str(RAIZ / "tools" / "stubgen" / "stubgen.py"), "--idl", "idl", "--api",
                            "api", "--out", "out"], cwd=tmp, capture_output=True, text=True)
        textos, invitado = {}, []
        if r.returncode == 0:
            for n in SALIDAS:
                ruta = Path(tmp, "out", n)
                if ruta.exists():
                    textos[n] = ruta.read_text()
            invitado = sorted(p.name for p in Path(tmp, "out", "guest").iterdir())
    return r.returncode, r.stderr.strip(), textos, invitado


class Produccion(unittest.TestCase):
    """The real map: 15 provisional entries of DOSCALLS and NLS 5."""

    @classmethod
    def setUpClass(cls):
        cls.codigo, cls.err, cls.t, cls.invitado = generar()

    def test_genera(self):
        self.assertEqual((self.codigo, self.err), (0, ""))

    def test_stub_y_exportacion(self):
        stubs = self.t["guest/doscalls_stubs.asm"]
        self.assertIn("; DOSCALLS.218 -> provisional: sin despacho (D-23)\npublic DosSetFileInfo\n", stubs)
        self.assertIn("    mov eax,0000100DAh\n", stubs)
        self.assertIn("export DosSetFileInfo.218\n", self.t["guest/doscalls_exports.lnk"])

    def test_sin_despacho(self):
        # Neither in gen_dispatch nor in gen_dispatch_known: the D-23 path.
        d = self.t["monitor/gen_dispatch.c"]
        self.assertNotIn("0x000100DAu", d)
        self.assertNotIn("api_doscalls_218", d)
        self.assertIn("case 0x0001011Au:", d)   # DosWrite (282), still dispatched

    def test_nls_provisional(self):
        self.assertIn("    mov eax,000020005h\n", self.t["guest/nls_stubs.asm"])
        lnk = self.t["guest/nls_exports.lnk"]
        self.assertIn("export DosQueryCtryInfo.5\n", lnk)
        self.assertIn("export DosQueryDBCSEnv.6=nls_query_dbcs_env\n", lnk)

    def test_nombre_de_la_dll(self):
        self.assertIn("const char *gen_dll_name(uint32_t id_dll);", self.t["monitor/gen_dispatch.h"])
        d = self.t["monitor/gen_dispatch.c"]
        for linea in ('    case 1u: return "DOSCALLS";', '    case 2u: return "NLS";', '    case 3u: return "VIOCALLS";',
                      '    case 4u: return "KBDCALLS";'):
            self.assertIn(linea, d)

    def test_modulos_de_16_bits(self):
        # Since Spec H6b (R6), VIOCALLS and KBDCALLS have their USE16 shims and exports (test_h6b).
        self.assertEqual(sorted(n for n in self.invitado if n.startswith(("viocalls", "kbdcalls"))),
                         ["kbdcalls_exports.lnk", "kbdcalls_stubs.asm", "viocalls_exports.lnk", "viocalls_stubs.asm"])


class Esquema(unittest.TestCase):
    """A provisional entry admits only ordinal, name, kind and source."""

    def rechaza(self, texto, cambio):
        codigo, err, _, _ = generar(("api/nls.toml", 'kind = "provisional"', cambio))
        self.assertEqual(codigo, 1, err)
        self.assertIn(texto, err)

    def test_sin_op(self):
        self.rechaza("op", 'kind = "provisional"\nop = "io.write"')

    def test_sin_params(self):
        self.rechaza("params", 'kind = "provisional"\nparams = []')

    def test_rango_privado(self):
        codigo, err, _, _ = generar(("api/nls.toml", "ordinal = 5\n", "ordinal = 0xFF05\n"))
        self.assertEqual(codigo, 1, err)
        self.assertIn("es de los ordinales privados", err)

    def test_sin_source(self):
        codigo, err, _, _ = generar(("api/nls.toml", PROVISIONAL.strip() + "\nsource",
                                     PROVISIONAL.strip() + "\nfuente"))
        self.assertEqual(codigo, 1, err)
        self.assertIn("entrada sin source", err)


if __name__ == "__main__":
    unittest.main()


class Texto(unittest.TestCase):
    """Spec H6, R5 (D-271, 1, with decision B of the IDL): the text service."""

    def setUp(self):
        sys.path.insert(0, str(RAIZ / "tools" / "stubgen"))
        import modelo

        self.m = modelo.cargar(RAIZ / "idl", RAIZ / "api")
        self.ops = {op.nombre: op for op in next(s for s in self.m.servicios if s.nombre == "text").operaciones}

    def test_una_peticion_por_llamada(self):
        # The cells and characters fit in one window: no fragment, max = the
        # window. Only tty goes in chunks, beyond the window (decision B).
        ventana = 1 << self.m.servidores.window_bits
        for nombre in ("write_chars", "write_cells", "read_cells"):
            op = self.ops[nombre]
            self.assertIsNone(op.suma, nombre)
            self.assertEqual(op.ventana.max, ventana, nombre)
        self.assertEqual(self.ops["tty"].suma, "written")
        self.assertTrue(self.ops["tty"].ventana.window)
        self.assertEqual([op.nombre for op in self.ops.values() if op.suma], ["tty"])

    def test_lectura_diferida(self):
        self.assertEqual([op.nombre for op in self.ops.values() if op.deferred], ["key_read"])
        self.assertIsNone(self.ops["key_read"].ventana)   # D-223: no deferral with a window

    def test_fila_y_columna(self):
        for nombre in ("write_chars", "write_cells", "read_cells", "scroll_up", "cursor_set"):
            self.assertIn("INVALID_ROW", self.ops[nombre].errores, nombre)
            self.assertIn("INVALID_COLUMN", self.ops[nombre].errores, nombre)
