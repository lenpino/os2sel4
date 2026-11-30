"""Tests of the stubgen changes of Spec H7, R3 (D-287, D-294): the [[constant]]
of a map file (include/gen_<dll>_const.h), fixed_value (an input with a map
constant), also_to (the guest value into a second input) and a conversion of
the value that an inout ptr reads (monitor.dup_target). They run on the real
idl/ and api/, changing one thing per test."""

import unittest

from test_h7 import DOSCALLS, generar


def funcion(c, inicio):
    """The text of the C function that starts with `inicio`, up to its closing brace."""
    i = c.index(inicio)
    return c[i:c.index("\n}\n", i) + 3]


DESPACHO = "monitor/gen_dispatch.c"


class ConstantesDelMapa(unittest.TestCase):
    def test_cabecera_de_doscalls(self):
        codigo, err, t = generar(leer=("include/gen_doscalls_const.h",))
        self.assertEqual((codigo, err), (0, ""))
        h = t["include/gen_doscalls_const.h"]
        for linea in ("#define GEN_DOSCALLS_FH_SETTABLE 0x7080u", "#define GEN_DOSCALLS_DUP_CLEAR 0x80u",
                      "#define GEN_DOSCALLS_INHERIT_EXCLUDE 0x80u", "#define GEN_DOSCALLS_INHERIT_CLEAR 0x4000u",
                      "#define GEN_DOSCALLS_CONSOLE_ATTRS 0x80042u"):
            self.assertIn(linea, h)
        # Every constant carries its source in the header.
        self.assertIn("HERENCIA-CONSOLA.TXT", h)
        self.assertNotIn("#include", h)

    def test_duplicada(self):
        codigo, err, _ = generar((DOSCALLS, 'name = "DUP_CLEAR"', 'name = "FH_SETTABLE"'))
        self.assertEqual(codigo, 1)
        self.assertIn("constante «FH_SETTABLE» duplicada", err)

    def test_sin_fuente(self):
        codigo, err, _ = generar((DOSCALLS, 'value = 0x7080\nsource = ', 'value = 0x7080\nsourcex = '))
        self.assertEqual(codigo, 1)
        self.assertIn("constant[0]", err)

    def test_valor_fuera_de_u32(self):
        codigo, err, _ = generar((DOSCALLS, "value = 0x7080\n", "value = 0x100000000\n"))
        self.assertEqual(codigo, 1)
        self.assertIn("constant[0].value", err)


class ValorFijo(unittest.TestCase):
    def test_genera_el_literal(self):
        codigo, err, t = generar(leer=(DESPACHO,))
        self.assertEqual((codigo, err), (0, ""))
        dup = funcion(t[DESPACHO], "static uint32_t api_doscalls_260(")
        self.assertIn("req.w[req.nwords++] = (gen_word_t)0x80u  /* GEN_DOSCALLS_DUP_CLEAR */;", dup)
        fh = funcion(t[DESPACHO], "static uint32_t api_doscalls_221(")
        self.assertIn("req.w[req.nwords++] = (gen_word_t)0x7080u  /* GEN_DOSCALLS_FH_SETTABLE */;", fh)
        # The bits of DosSetFHState are checked before the call (87).
        self.assertLess(fh.index("return ERROR_INVALID_PARAMETER;"), fh.index("gen_call("))

    def test_constante_inexistente(self):
        codigo, err, _ = generar((DOSCALLS, 'fixed_value = { clear = "DUP_CLEAR" }',
                                  'fixed_value = { clear = "NO_EXISTE" }'))
        self.assertEqual(codigo, 1)
        self.assertIn("la constante «NO_EXISTE» no existe en el archivo", err)

    def test_campo_inexistente(self):
        codigo, err, _ = generar((DOSCALLS, 'fixed_value = { clear = "DUP_CLEAR" }',
                                  'fixed_value = { borrar = "DUP_CLEAR" }'))
        self.assertEqual(codigo, 1)
        self.assertIn("«borrar» no existe en objects.dup.in", err)

    def test_campo_ya_enlazado(self):
        codigo, err, _ = generar((DOSCALLS, 'fixed_value = { clear = "DUP_CLEAR" }',
                                  'fixed_value = { clear = "DUP_CLEAR", index = "DUP_CLEAR" }'))
        self.assertEqual(codigo, 1)
        self.assertIn("ya está enlazado", err)

    def test_sin_valor_fijo_falta_la_entrada(self):
        codigo, err, _ = generar((DOSCALLS, 'fixed_value = { clear = "DUP_CLEAR" }\n', ''))
        self.assertEqual(codigo, 1)
        self.assertIn("la entrada «clear» de objects.dup no está enlazada", err)


class TambienA(unittest.TestCase):
    def test_genera_el_valor_del_invitado(self):
        codigo, err, t = generar(leer=(DESPACHO,))
        self.assertEqual((codigo, err), (0, ""))
        f = funcion(t[DESPACHO], "static uint32_t api_doscalls_273_cuerpo(")
        # mode gets the converted value; attrs, fsOpenMode (a[6]) as the guest gave it.
        self.assertIn("req.w[req.nwords++] = w_mode;", f)
        self.assertIn("req.w[req.nwords++] = (gen_word_t)a[6];", f)

    def test_sin_to(self):
        codigo, err, _ = generar((DOSCALLS, '{ name = "hFile", type = "u32", to = "index" },\n  { name = "pMode"',
                                  '{ name = "hFile", type = "u32", also_to = "index" },\n  { name = "pMode"'))
        self.assertEqual(codigo, 1)
        self.assertIn("also_to solo se admite en un u32 con to", err)

    def test_entrada_inexistente(self):
        codigo, err, _ = generar((DOSCALLS, 'to = "mode", also_to = "attrs"', 'to = "mode", also_to = "atributos"'))
        self.assertEqual(codigo, 1)
        self.assertIn("«atributos» no es una entrada u32 de objects.open", err)

    def test_entrada_ya_enlazada(self):
        codigo, err, _ = generar((DOSCALLS, 'to = "mode", also_to = "attrs"', 'to = "mode", also_to = "cbfile"'))
        self.assertEqual(codigo, 1)

    def test_sin_also_to_falta_la_entrada(self):
        codigo, err, _ = generar((DOSCALLS, 'to = "mode", also_to = "attrs", ', 'to = "mode", '))
        self.assertEqual(codigo, 1)
        self.assertIn("la entrada «attrs» de objects.open no está enlazada", err)


class ConversionInout(unittest.TestCase):
    def test_convierte_lo_leido_y_escribe_from(self):
        codigo, err, t = generar(leer=(DESPACHO, "monitor/gen_dispatch.h"))
        self.assertEqual((codigo, err), (0, ""))
        f = funcion(t[DESPACHO], "static uint32_t api_doscalls_260(")
        self.assertIn("if (gen_guest_read(a[1], &v_pHfile, 4) != 0)", f)
        self.assertIn("if (!gen_monitor_dup_target(v_pHfile, &w_target))", f)
        self.assertIn("o_pHfile = os_handle_index(os_handle(rep.w[1]));", f)
        self.assertIn("bool gen_monitor_dup_target(uint32_t destino, gen_word_t *out);", t["monitor/gen_dispatch.h"])

    def test_solo_en_inout(self):
        codigo, err, _ = generar((DOSCALLS, '{ name = "pHfile", type = "ptr", dir = "inout"',
                                  '{ name = "pHfile", type = "ptr", dir = "out"'))
        self.assertEqual(codigo, 1)

    def test_una_tabla_sigue_siendo_ambigua(self):
        codigo, err, _ = generar((DOSCALLS, 'convert = "monitor.dup_target", from = "h" }',
                                  'from = "h", values = { tabla = [[0, 0]], else = "INTERNAL", source = "x" } }'))
        self.assertEqual(codigo, 1)
        self.assertIn("un inout con tabla o range_error es ambiguo", err)


if __name__ == "__main__":
    unittest.main()
