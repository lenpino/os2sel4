"""Tests of the stubgen changes of Spec H7, R4 (D-295, D-296): defers of
servers.toml (an implementer defers operations of io, and only of io), the
deferred reply with the bytes of a window output, io.read with the total and
the offset of every chunk, and DosCreatePipe. They run on the real idl/ and
api/, changing one thing per test."""

import unittest

from test_h7 import DOSCALLS, generar

SERVERS = "idl/servers.toml"
DEFERS = 'defers = ["io.read", "io.write"]'
PIPES_IO = "servers/pipes/gen_io_demux.c"
PIPES_IO_H = "servers/pipes/gen_io_demux.h"
FILES_IO = "servers/files/gen_io_demux.c"
CONSOLE_IO = "servers/console/gen_io_demux.c"
CONSOLE_IO_H = "servers/console/gen_io_demux.h"


def funcion(c, inicio):
    """The text of the C function that starts with `inicio`, up to its closing brace."""
    i = c.index(inicio)
    return c[i:c.index("\n}\n", i) + 3]


def caso(c, etiqueta):
    """The case of a label in a demultiplexer, up to the next case."""
    i = c.index(f"case 0x{etiqueta:04X}u: {{")
    j = c.find("    case 0x", i + 10)
    return c[i:j if j != -1 else len(c)]


class Defers(unittest.TestCase):
    def test_pipes_difiere_io(self):
        codigo, err, t = generar(leer=(PIPES_IO, PIPES_IO_H, FILES_IO, CONSOLE_IO))
        self.assertEqual((codigo, err), (0, ""))
        for etiqueta in (0x0901, 0x0905):   # io.write and io.read
            self.assertIn("if (gen_defer_taken())", caso(t[PIPES_IO], etiqueta))
        for etiqueta in (0x0902, 0x0903, 0x0904):   # flush, seek and query: synchronous
            self.assertNotIn("gen_defer_taken", caso(t[PIPES_IO], etiqueta))
        h = t[PIPES_IO_H]
        self.assertIn("gen_token_t gen_io_write_defer(const struct gen_caller *caller);", h)
        self.assertIn("void gen_io_write_reply(gen_token_t token, enum os_status st, os_size_t written);", h)
        self.assertIn("void gen_io_read_reply(gen_token_t token, enum os_status st, const uint8_t *buf, "
                      "uint32_t buf_len, os_size_t n);", h)

    def test_files_no_difiere(self):
        # D-296 (3): the same protocol, no deferral in files.
        codigo, err, t = generar(leer=(FILES_IO,))
        self.assertEqual((codigo, err), (0, ""))
        self.assertNotIn("gen_defer", t[FILES_IO])

    def test_consola_difiere_solo_io_read(self):
        # Spec H10, H10c (D-347, 4): console waits for a line with a deferred
        # reply of io.read; its other operations stay synchronous.
        codigo, err, t = generar(leer=(CONSOLE_IO, CONSOLE_IO_H))
        self.assertEqual((codigo, err), (0, ""))
        self.assertIn("if (gen_defer_taken())", caso(t[CONSOLE_IO], 0x0905))
        for etiqueta in (0x0901, 0x0902, 0x0903, 0x0904):   # write, flush, seek and query
            self.assertNotIn("gen_defer_taken", caso(t[CONSOLE_IO], etiqueta))
        h = t[CONSOLE_IO_H]
        self.assertIn("gen_token_t gen_io_read_defer(const struct gen_caller *caller);", h)
        self.assertNotIn("gen_io_write_defer", h)

    def test_respuesta_con_bytes(self):
        codigo, err, t = generar(leer=(PIPES_IO,))
        self.assertEqual((codigo, err), (0, ""))
        f = funcion(t[PIPES_IO], "void gen_io_read_reply(")
        self.assertIn("rep.nsegs = 1u;", f)
        self.assertIn("rep.seg[0] = (uint8_t *)buf;", f)
        self.assertIn("rep.seg_len[0] = buf_len;", f)
        self.assertIn("rep.w[1] = (gen_word_t)os_size_v(n);", f)
        # The write reply carries no bytes.
        self.assertIn("rep.nsegs = 0;", funcion(t[PIPES_IO], "void gen_io_write_reply("))
        self.assertNotIn("= (uint8_t *)", funcion(t[PIPES_IO], "void gen_io_write_reply("))

    def test_otro_protocolo(self):
        codigo, err, _ = generar((SERVERS, DEFERS, 'defers = ["io.read", "objref.add"]'))
        self.assertEqual(codigo, 1)
        self.assertIn("«objref.add»: solo se difieren operaciones de io (D-296, 2)", err)

    def test_servicio_no_protocolo(self):
        codigo, err, _ = generar((SERVERS, DEFERS, 'defers = ["objects.query"]'))
        self.assertEqual(codigo, 1)
        self.assertIn("solo se difieren operaciones de io", err)

    def test_operacion_inexistente(self):
        codigo, err, _ = generar((SERVERS, DEFERS, 'defers = ["io.peek"]'))
        self.assertEqual(codigo, 1)
        self.assertIn("«io.peek» no es una operación de la IDL", err)

    def test_forma(self):
        codigo, err, _ = generar((SERVERS, DEFERS, 'defers = ["io"]'))
        self.assertEqual(codigo, 1)
        self.assertIn("«io» no es «servicio.operación»", err)

    def test_repetida(self):
        codigo, err, _ = generar((SERVERS, DEFERS, 'defers = ["io.read", "io.read"]'))
        self.assertEqual(codigo, 1)
        self.assertIn("«io.read» repetido", err)

    def test_sin_banco(self):
        codigo, err, _ = generar((SERVERS, "deferred_slots = 1024        # every thread may wait: max_tasks × max_threads\n"
                                  + DEFERS, DEFERS))
        self.assertEqual(codigo, 1)
        self.assertIn("el servidor «pipes» no tiene deferred_slots (D-200)", err)

    def test_sin_implementar_io(self):
        # The console, which defers io.read since H10c, without io among its protocols.
        codigo, err, _ = generar((SERVERS, 'implements = ["io", "objref", "xfer", "proclife", "interrupt"]\nexit_order = 3',
                                  'implements = ["objref", "xfer", "proclife", "interrupt"]\nexit_order = 3'))
        self.assertEqual(codigo, 1)
        self.assertIn("«io.read»: el servidor no implementa io", err)


class IoRead(unittest.TestCase):
    def test_total_y_desplazamiento(self):
        codigo, err, t = generar(leer=("monitor/gen_dispatch.c", "client/gen_io_client.c"))
        self.assertEqual((codigo, err), (0, ""))
        # DosRead: every chunk carries the total of the call and its offset (D-296, 2).
        # The body: since d3 DosRead has on_error and a wrapper (precision of D-128).
        f = funcion(t["monitor/gen_dispatch.c"], "static uint32_t api_doscalls_281_cuerpo(")
        self.assertIn("req.w[3] = hecho;", f)
        # The client stub of io.read too.
        self.assertIn("req.w[3] = v_hecho;", funcion(t["client/gen_io_client.c"], "enum os_status gen_io_read("))


class CreatePipe(unittest.TestCase):
    def test_entrada(self):
        codigo, err, t = generar(leer=("monitor/gen_dispatch.c", "include/gen_doscalls_const.h"))
        self.assertEqual((codigo, err), (0, ""))
        f = funcion(t["monitor/gen_dispatch.c"], "static uint32_t api_doscalls_239(")
        self.assertIn("/* GEN_DOSCALLS_PIPE_READ_ATTRS */", f)
        self.assertIn("/* GEN_DOSCALLS_PIPE_WRITE_ATTRS */", f)
        self.assertIn("gen_monitor_pipe_size(", f)
        h = t["include/gen_doscalls_const.h"]
        for linea in ("#define GEN_DOSCALLS_PIPE_READ_ATTRS 0x10u", "#define GEN_DOSCALLS_PIPE_WRITE_ATTRS 0x11u",
                      "#define GEN_DOSCALLS_PIPE_DEFAULT_SIZE 0x200u"):
            self.assertIn(linea, h)

    def test_sin_pipes_no_se_despacha(self):
        # A configuration without the pipes server leaves DosCreatePipe out (Spec S12, R4).
        codigo, err, t = generar(servers="test/h6b/servers.toml", leer=("monitor/gen_dispatch.c",))
        self.assertEqual((codigo, err), (0, ""))
        self.assertNotIn("api_doscalls_239(", t["monitor/gen_dispatch.c"])


if __name__ == "__main__":
    unittest.main()
