"""Tests of the stubgen changes of Spec H6b, R3 (D-275, 9): the closed table
of hooks of the monitor (monitor.ldt_alloc, monitor.ldt_free and
monitor.ldt_exit). They run on the real idl/ and api/, changing one thing per
test."""

import unittest

from test_h6 import generar


def funcion(c, nombre):
    """Text of the dispatch function of DOSCALLS.<ordinal> in gen_dispatch.c."""
    i = c.index(f"static uint32_t {nombre}(")
    return c[i:c.index("\n}\n", i)]


class Produccion(unittest.TestCase):
    """The real map: the three hooks of the LDT."""

    @classmethod
    def setUpClass(cls):
        cls.codigo, cls.err, cls.t, _ = generar()

    def test_genera(self):
        self.assertEqual((self.codigo, self.err), (0, ""))

    def test_prototipos(self):
        h = self.t["monitor/gen_dispatch.h"]
        for p in ("void gen_monitor_ldt_alloc(uint32_t addr, uint32_t size, uint32_t flags);",
                  "void gen_monitor_ldt_free(uint32_t addr, uint32_t size);",
                  "void gen_monitor_ldt_exit(uint32_t action);"):
            self.assertIn(p, h)

    def test_alloc_tras_respuesta_correcta(self):
        f = funcion(self.t["monitor/gen_dispatch.c"], "api_doscalls_299")
        g = f.index("gen_monitor_ldt_alloc((uint32_t)rep.w[1], (uint32_t)((gen_word_t)a[1]), (uint32_t)((gen_word_t)a[2]));")
        # Only with APIRET 0, after the translation and before ppb is written.
        self.assertIn("    if (ret == 0) {  /* hook monitor.ldt_alloc */", f)
        self.assertLess(f.index("switch (rep.w[0])"), g)
        self.assertLess(g, f.index("gen_guest_write"))

    def test_free_con_size(self):
        f = funcion(self.t["monitor/gen_dispatch.c"], "api_doscalls_304")
        self.assertIn("gen_monitor_ldt_free((uint32_t)((gen_word_t)a[0]), (uint32_t)rep.w[1]);", f)
        self.assertIn("        if (rep.nwords < 2)", f)

    def test_exit_antes_de_enviar(self):
        f = funcion(self.t["monitor/gen_dispatch.c"], "api_doscalls_234")
        g = f.index("gen_monitor_ldt_exit((uint32_t)((gen_word_t)a[0]));")
        # After the arguments are read (unreadable: an error, nothing retired), before the send.
        self.assertLess(f.index("gen_guest_read(args"), g)
        self.assertLess(g, f.index("gen_send("))

    def test_sin_gancho_en_otras(self):
        c = self.t["monitor/gen_dispatch.c"]
        self.assertEqual(c.count("gen_monitor_ldt_alloc("), 1)
        self.assertEqual(c.count("gen_monitor_ldt_free("), 1)
        self.assertEqual(c.count("gen_monitor_ldt_exit("), 1)


class Esquema(unittest.TestCase):
    """Only the names of the table, with the fields they need."""

    def rechaza(self, viejo, nuevo, texto):
        codigo, err, _, _ = generar(("api/doscalls.toml", viejo, nuevo))
        self.assertEqual(codigo, 1, err)
        self.assertIn(texto, err)

    def test_nombre_desconocido(self):
        self.rechaza('hook = "monitor.ldt_alloc"', 'hook = "monitor.otro"', "no es uno de")

    def test_campos_que_faltan(self):
        # DosFreeMem has no flags input.
        self.rechaza('hook = "monitor.ldt_free"', 'hook = "monitor.ldt_alloc"', "necesita el campo u32 «flags»")

    def test_antes_solo_con_entradas(self):
        # The action is an input of os2proc.exit; DosAllocMem has none.
        self.rechaza('hook = "monitor.ldt_alloc"', 'hook = "monitor.ldt_exit"', "entre sus entradas")

    def test_despues_requiere_respuesta(self):
        self.rechaza('hook = "monitor.ldt_exit"', 'hook = "monitor.ldt_free"', "y con respuesta")


if __name__ == "__main__":
    unittest.main()
