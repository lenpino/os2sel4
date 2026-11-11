"""Tests of the stubgen changes of Spec S12, R1 (D-255, 2): fragment.total and
fragment.offset, which make every chunk carry the total length of the call and
its own offset, and io.read with an output by the transfer window (D-224, 1
and 2). They run on the real idl/ and api/, changing one thing per test."""

import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[3]

IO = "idl/core/io.toml"
FRAG = 'fragment = { sum = "written", total = "total", offset = "chunk_off" }'


def generar(*cambios, extra=None):
    """Runs stubgen on a copy of idl/ and api/, with replacements and an optional
    idl/core/prueba.toml; returns (code, stderr, {generated file: text})."""
    with tempfile.TemporaryDirectory() as tmp:
        for d in ("idl", "api"):
            shutil.copytree(RAIZ / d, Path(tmp, d))
        for archivo, viejo, nuevo in cambios:
            ruta = Path(tmp, archivo)
            texto = ruta.read_text()
            assert viejo in texto, "el cambio no se aplica"
            ruta.write_text(texto.replace(viejo, nuevo, 1))
        if extra:
            Path(tmp, "idl/core/prueba.toml").write_text(extra)
        r = subprocess.run([sys.executable, str(RAIZ / "tools" / "stubgen" / "stubgen.py"), "--idl", "idl", "--api",
                            "api", "--out", "out"], cwd=tmp, capture_output=True, text=True)
        textos = {}
        if r.returncode == 0:
            for n in ("servers/console/gen_io_demux.c", "servers/console/gen_io_demux.h", "monitor/gen_dispatch.c",
                      "client/gen_io_client.c", "client/gen_io_client.h"):
                textos[n] = Path(tmp, "out", n).read_text()
    return r.returncode, r.stderr.strip(), textos


def funcion(texto, inicio):
    """Text from inicio up to the closing brace at column 0."""
    i = texto.index(inicio)
    return texto[i:texto.index("\n}\n", i)]


def caso(texto, etiqueta):
    """Block of the demultiplexer for the label (not the one of declarado())."""
    i = texto.index(f"    case 0x{etiqueta:04X}u: {{")
    return texto[i:texto.index("\n    }\n", i)]


class Produccion(unittest.TestCase):
    """The real io.toml: io.write declares the attribute, io.read exists."""

    @classmethod
    def setUpClass(cls):
        cls.codigo, cls.err, cls.t = generar()

    def test_genera(self):
        self.assertEqual((self.codigo, self.err), (0, ""))

    def test_prototipo_del_servidor(self):
        h = self.t["servers/console/gen_io_demux.h"]
        self.assertIn("kal42_ipc_io_write(const struct gen_caller *caller, os_handle_t h, const uint8_t *buf, "
                      "uint32_t buf_len, os_size_t total, os_size_t chunk_off, os_size_t *written);", h)
        self.assertIn("kal42_ipc_io_read(const struct gen_caller *caller, os_handle_t h, uint8_t *buf, "
                      "uint32_t buf_cap, os_size_t *n);", h)

    def test_demux_valida_el_trozo_dentro_de_la_llamada(self):
        c = caso(self.t["servers/console/gen_io_demux.c"], 0x0901)
        self.assertIn("req->nwords != 4", c)
        # Words: 0 handle, 1 window length, 2 total, 3 offset.
        self.assertIn("req->w[3] > req->w[2]", c)
        self.assertIn("(req->w[1] != 0 ? req->w[1] : (gen_word_t)req->seg_len[0]) > req->w[2] - req->w[3]", c)
        self.assertIn("buf_v, buf_n, os_size(req->w[2]), os_size(req->w[3]), &written);", c)

    def test_monitor_llena_cada_trozo(self):
        c = funcion(self.t["monitor/gen_dispatch.c"], "static uint32_t api_doscalls_282(")
        bucle = c[c.index("do {"):c.index("} while")]
        self.assertIn("req.w[2] = len_pBuffer;", bucle)
        self.assertIn("req.w[3] = hecho;", bucle)
        # Both words go in the request before the loop, after the window word.
        antes = c[:c.index("do {")]
        self.assertLess(antes.index("longitud por la ventana"), antes.index("total de la llamada"))

    def test_cliente_nativo_llena_cada_trozo(self):
        c = funcion(self.t["client/gen_io_client.c"], "enum os_status gen_io_write(")
        self.assertIn("req.w[req.nwords++] = buf_len;", c)
        bucle = c[c.index("do {"):c.index("} while")]
        self.assertIn("req.w[3] = v_hecho;", bucle)
        # The prototype of the client does not change: the words are internal.
        self.assertIn("enum os_status gen_io_write(uint32_t h, const void *buf, uint32_t buf_len, os_size_t *written);",
                      self.t["client/gen_io_client.h"])

    def test_io_read_por_ventana(self):
        c = caso(self.t["servers/console/gen_io_demux.c"], 0x0905)
        self.assertIn("req->nwords != 2", c)
        self.assertIn("GEN_WINDOW_SERVER(caller->pid, caller->tid)", c)
        self.assertIn("rep->w[1] = (gen_word_t)os_size_v(n);", c)
        self.assertIn("enum os_status gen_io_read(uint32_t h, void *buf, uint32_t buf_cap, os_size_t *n);",
                      self.t["client/gen_io_client.h"])

    def test_io_read_sin_api_en_el_mapa(self):
        # R1 does not map DosRead: the monitor has no code for io.read.
        self.assertNotIn("0x0905u", self.t["monitor/gen_dispatch.c"])


class Esquema(unittest.TestCase):
    """Rejection of invalid values of the attribute."""

    def rechaza(self, nuevo, texto):
        codigo, err, _ = generar((IO, FRAG, nuevo))
        self.assertEqual(codigo, 1, err)
        self.assertIn(texto, err)

    def test_total_sin_offset(self):
        self.rechaza('fragment = { sum = "written", total = "total" }', "total y offset van juntos")

    def test_offset_sin_total(self):
        self.rechaza('fragment = { sum = "written", offset = "chunk_off" }', "total y offset van juntos")

    def test_mismo_nombre(self):
        self.rechaza('fragment = { sum = "written", total = "t", offset = "t" }', "repite el nombre de total")

    def test_nombre_de_un_campo(self):
        self.rechaza('fragment = { sum = "written", total = "buf", offset = "chunk_off" }', "ya es un campo")
        self.rechaza('fragment = { sum = "written", total = "total", offset = "written" }', "ya es un campo")

    def test_no_texto(self):
        codigo, err, _ = generar((IO, FRAG, 'fragment = { sum = "written", total = 3, offset = "chunk_off" }'))
        self.assertEqual(codigo, 1, err)
        self.assertIn("fragment.total", err)

    def test_nombre_invalido(self):
        codigo, err, _ = generar((IO, FRAG, 'fragment = { sum = "written", total = "Total-1", offset = "o" }'))
        self.assertEqual(codigo, 1, err)
        self.assertIn("fragment.total", err)

    def test_clave_desconocida(self):
        self.rechaza('fragment = { sum = "written", total = "total", offset = "chunk_off", id = "x" }',
                     "clave desconocida")

    def test_sin_atributo_no_cambia_la_operacion(self):
        codigo, err, t = generar((IO, FRAG, 'fragment = { sum = "written" }'))
        self.assertEqual((codigo, err), (0, ""))
        c = caso(t["servers/console/gen_io_demux.c"], 0x0901)
        self.assertIn("req->nwords != 2", c)
        self.assertIn("buf_v, buf_n, &written);", c)


class SinVentana(unittest.TestCase):
    """The attribute on a fragmentable bytes without window: the monitor loop of
    D-24 and the single message of the native client fill it too."""

    TOML = """
[service]
name = "pruebatr"
id = 45
server = "console"

[[op]]
name = "envia"
id = 1
reply = true
fragment = { sum = "n", total = "tot", offset = "desde" }
errors = []
in = [
  { name = "x",   type = "u32" },
  { name = "buf", type = "bytes", max = 100000 },
]
out = [
  { name = "n", type = "size" },
]
"""

    def test_genera_y_valida(self):
        with tempfile.TemporaryDirectory() as tmp:
            for d in ("idl", "api"):
                shutil.copytree(RAIZ / d, Path(tmp, d))
            Path(tmp, "idl/core/prueba.toml").write_text(self.TOML)
            r = subprocess.run([sys.executable, str(RAIZ / "tools" / "stubgen" / "stubgen.py"), "--idl", "idl",
                                "--api", "api", "--out", "out"], cwd=tmp, capture_output=True, text=True)
            self.assertEqual((r.returncode, r.stderr.strip()), (0, ""))
            demux = Path(tmp, "out/servers/console/gen_pruebatr_demux.c").read_text()
            cliente = Path(tmp, "out/client/gen_pruebatr_client.c").read_text()
        # Words: 0 x, 1 total, 2 offset (no window word).
        self.assertIn("req->nwords != 3", demux)
        self.assertIn("req->w[2] > req->w[1] || (gen_word_t)req->seg_len[0] > req->w[1] - req->w[2]", demux)
        self.assertIn("os_size(req->w[1]), os_size(req->w[2]), &n)", demux)
        self.assertIn("req.w[req.nwords++] = buf_len;  /* tot */", cliente)
        self.assertIn("req.w[req.nwords++] = 0;  /* desde */", cliente)


if __name__ == "__main__":
    unittest.main()
