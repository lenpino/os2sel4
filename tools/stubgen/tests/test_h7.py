"""Tests of the stubgen changes of Spec H7, R1 (D-281, D-289): the named
constants of a service ([[constant]], include/gen_<service>_const.h), the
conversion monitor.open_mode after the bits table of fsOpenMode, and the
protocol files, which has no implementer in the images without the server
files. They run on the real idl/ and api/, changing one thing per test."""

import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[3]


def generar(*cambios, servers=None, leer=()):
    """Runs stubgen on a copy of idl/ and api/ with replacements; returns (code, stderr, {file: text})."""
    with tempfile.TemporaryDirectory() as tmp:
        for d in ("idl", "api"):
            shutil.copytree(RAIZ / d, Path(tmp, d))
        for archivo, viejo, nuevo in cambios:
            ruta = Path(tmp, archivo)
            texto = ruta.read_text()
            assert viejo in texto, f"el cambio no se aplica: {viejo}"
            ruta.write_text(texto.replace(viejo, nuevo, 1))
        args = [sys.executable, str(RAIZ / "tools" / "stubgen" / "stubgen.py"), "--idl", "idl", "--api", "api",
                "--out", "out"]
        if servers:
            args += ["--servers", str(RAIZ / servers)]
        r = subprocess.run(args, cwd=tmp, capture_output=True, text=True)
        textos = {}
        if r.returncode == 0:
            for n in leer:
                textos[n] = Path(tmp, "out", n).read_text()
            textos["(include)"] = sorted(f.name for f in Path(tmp, "out", "include").glob("*.h"))
    return r.returncode, r.stderr.strip(), textos


OBJREF = "idl/core/objref.toml"
DOSCALLS = "api/doscalls.toml"
MODO = 'to = "mode", also_to = "attrs", convert = "monitor.open_mode", bits = '


class Constantes(unittest.TestCase):
    def test_cabecera_de_objref(self):
        codigo, err, t = generar(leer=("include/gen_objref_const.h",))
        self.assertEqual((codigo, err), (0, ""))
        h = t["include/gen_objref_const.h"]
        for linea in ("#define GEN_OBJREF_OPEN_EXISTING 0x1u", "#define GEN_OBJREF_OPEN_REPLACE 0x2u",
                      "#define GEN_OBJREF_OPEN_CREATE 0x4u", "#define GEN_OBJREF_MODE_READ 0x1u",
                      "#define GEN_OBJREF_MODE_WRITE 0x2u", "#define GEN_OBJREF_MODE_DENY_READ 0x4u",
                      "#define GEN_OBJREF_MODE_DENY_WRITE 0x8u", "#define GEN_OBJREF_MODE_DEVICE 0x10u",
                      "#define GEN_OBJREF_ACTION_EXISTED 0x1u", "#define GEN_OBJREF_ACTION_CREATED 0x2u",
                      "#define GEN_OBJREF_ACTION_REPLACED 0x3u"):
            self.assertIn(linea, h)
        self.assertNotIn("#include", h)

    def test_sin_constantes_no_hay_cabecera(self):
        codigo, err, t = generar()
        self.assertEqual(codigo, 0, err)
        # Spec H7, R3 (D-294, 3): the map of DOSCALLS has constants of its own;
        # since Spec H7b (R2), os2proc too (the actions of os2proc.exception).
        self.assertEqual([n for n in t["(include)"] if n.endswith("_const.h")],
                         ["gen_doscalls_const.h", "gen_files_const.h", "gen_objref_const.h", "gen_os2proc_const.h"])

    def test_duplicada(self):
        codigo, err, _ = generar((OBJREF, 'name = "OPEN_REPLACE"', 'name = "OPEN_EXISTING"'))
        self.assertEqual(codigo, 1)
        self.assertIn("constante «OPEN_EXISTING» duplicada", err)

    def test_nombre_en_mayusculas(self):
        codigo, err, _ = generar((OBJREF, 'name = "OPEN_REPLACE"', 'name = "open_replace"'))
        self.assertEqual(codigo, 1)
        self.assertIn("constant[1].name", err)

    def test_valor_fuera_de_u32(self):
        codigo, err, _ = generar((OBJREF, "value = 0x10\n", "value = 0x100000000\n"))
        self.assertEqual(codigo, 1)
        self.assertIn("constant[7].value", err)

    def test_clave_desconocida(self):
        codigo, err, _ = generar((OBJREF, 'name = "MODE_DEVICE"\nvalue = 0x10', 'name = "MODE_DEVICE"\nvalue = 0x10\ndoc = "x"'))
        self.assertEqual(codigo, 1)
        self.assertIn("constant[7]", err)


class ModoNeutral(unittest.TestCase):
    def test_convierte_despues_de_la_tabla(self):
        codigo, err, t = generar(leer=("monitor/gen_dispatch.c", "monitor/gen_dispatch.h"))
        self.assertEqual((codigo, err), (0, ""))
        c = t["monitor/gen_dispatch.c"]
        i = c.index("static uint32_t api_doscalls_273_cuerpo(")
        f = c[i:c.index("\n}\n", i)]
        tabla = f.index("/* fsOpenMode: bits (")
        conv = f.index("if (!gen_monitor_open_mode((uint32_t)w_mode, &w_mode))")
        self.assertLess(tabla, conv)
        self.assertLess(conv, f.index("motivo = gen_monitor_file_name("))   # 87 before the name (S12 R4)
        self.assertIn("bool gen_monitor_open_mode(uint32_t fs_open_mode, gen_word_t *out);",
                      t["monitor/gen_dispatch.h"])

    def test_sin_tabla_bits(self):
        codigo, err, _ = generar((DOSCALLS, MODO, 'to = "mode", also_to = "attrs", convert = "monitor.open_mode", values = '))
        self.assertEqual(codigo, 1)
        self.assertIn("convert no se combina con values", err)

    def test_solo_con_bits(self):
        codigo, err, _ = generar((DOSCALLS, 'to = "mode", also_to = "attrs", convert = "monitor.open_mode", bits = { tabla',
                                  'to = "mode", also_to = "attrs", convert = "monitor.open_mode", source_x = { tabla'))
        self.assertEqual(codigo, 1)

    def test_otra_conversion_no_admite_bits(self):
        codigo, err, _ = generar((DOSCALLS, MODO, 'to = "mode", also_to = "attrs", convert = "monitor.tick_deadline", bits = '))
        self.assertEqual(codigo, 1)
        self.assertIn("convert no se combina con bits", err)


class ProtocoloFiles(unittest.TestCase):
    def test_imagen_sin_files(self):
        codigo, err, t = generar(servers="test/s3/servers.toml", leer=("include/gen_transport.h",))
        self.assertEqual((codigo, err), (0, ""))
        self.assertIn("#define GEN_IMPLEMENTS_FILES (0u)", t["include/gen_transport.h"])

    def test_produccion(self):
        codigo, err, t = generar(leer=("include/gen_transport.h", "client/gen_files_client.h",
                                       "servers/files/gen_files_demux.h"))
        self.assertEqual((codigo, err), (0, ""))
        self.assertIn("#define GEN_IMPLEMENTS_FILES ((1u << GEN_SERVER_FILES))", t["include/gen_transport.h"])
        self.assertIn("enum os_status gen_files_hold(uint32_t server, os_procid_t proc, uint32_t mode, "
                      "const void *name, uint32_t name_len, uint32_t *hold, uint64_t *file, uint64_t *size);",   # Spec H10, H10a
                      t["client/gen_files_client.h"])
        self.assertIn("kal42_ipc_files_hold(const struct gen_caller *caller, os_procid_t proc, uint32_t mode, "
                      "const uint8_t *name, uint32_t name_len, uint32_t *hold, uint64_t *file, uint64_t *size);",
                      t["servers/files/gen_files_demux.h"])

    def test_otro_protocolo_sin_implementadores_sigue_rechazado(self):
        codigo, err, _ = generar(("idl/servers.toml", 'implements = ["io", "objref", "xfer", "proclife", "files"]',
                                  'implements = ["objref", "xfer", "proclife", "files"]'),
                                 ("idl/servers.toml", 'implements = ["io", "objref", "xfer", "proclife", "interrupt"]',
                                  'implements = ["objref", "xfer", "proclife", "interrupt"]'),
                                 # Spec H7, R4: pipes implements io too, and defers two of its operations.
                                 ("idl/servers.toml", 'implements = ["io", "objref", "xfer", "proclife", "interrupt"]',
                                  'implements = ["objref", "xfer", "proclife", "interrupt"]'),
                                 ("idl/servers.toml", 'defers = ["io.read", "io.write"]\n', ""))
        self.assertEqual(codigo, 1)
        self.assertIn("el protocolo «io» no tiene implementadores", err)


if __name__ == "__main__":
    unittest.main()
