"""Tests of the stubgen changes of Spec H6b, R3 (D-275, 9): the closed table
of hooks of the monitor (monitor.ldt_alloc, monitor.ldt_free and
monitor.ldt_exit); and of R6 (D-274, D-279): the 16-bit maps (pascal16, u16,
ptr16), their USE16 shims with retf n, gen_id16, gen_frame16 and the reading
of the frame. They run on the real idl/ and api/, changing one thing per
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


class Mapas16(unittest.TestCase):
    """Spec H6b, R6: the fourteen 16-bit entries of VIOCALLS and KBDCALLS."""

    @classmethod
    def setUpClass(cls):
        cls.codigo, cls.err, cls.t, _ = generar()

    def test_genera(self):
        self.assertEqual((self.codigo, self.err), (0, ""))

    def test_shim_use16_con_retf_n(self):
        asm = self.t["guest/viocalls_stubs.asm"]
        self.assertIn("_TEXT16 segment word public use16 'CODE'", asm)
        self.assertNotIn("lea edx", asm)
        # VioGetMode(PVIOMODEINFO, HVIO): 4 + 2; VioScrollUp: five USHORT, a pointer and the handle.
        self.assertIn("VioGetMode proc far\n    mov eax,000030015h\n    db 0Fh, 01h, 0C1h ; vmcall\n    retf 6\n", asm)
        self.assertIn("    mov eax,000030007h\n    db 0Fh, 01h, 0C1h ; vmcall\n    retf 16\n", asm)
        kbd = self.t["guest/kbdcalls_stubs.asm"]
        self.assertIn("KbdFlushBuffer proc far\n    mov eax,00004000Dh\n    db 0Fh, 01h, 0C1h ; vmcall\n    retf 2\n", kbd)
        self.assertEqual(asm.count(" proc far"), 10)
        self.assertEqual(kbd.count(" proc far"), 4)

    def test_exportaciones_por_ordinal(self):
        lnk = self.t["guest/viocalls_exports.lnk"]
        for o, n in ((21, "VioGetMode"), (9, "VioGetCurPos"), (24, "VioReadCellStr"), (3, "VioGetAnsi")):
            self.assertIn(f"export {n}.{o}", lnk)

    def test_mascara_de_16_bits(self):
        c = self.t["monitor/gen_dispatch.c"]
        # D-279 (3): bits 3 (VIOCALLS) and 4 (KBDCALLS); not 5 (TEXT32) nor 1 (DOSCALLS).
        self.assertIn("    case 0u: return (int)(0x0000000000000018ull >> (d & 63u) & 1u);", c)
        self.assertIn("int gen_id16(uint32_t eax);", self.t["monitor/gen_dispatch.h"])

    def test_marcos(self):
        c = self.t["monitor/gen_dispatch.c"]
        for eax, n in ((0x00030015, 6), (0x00030018, 14), (0x00030007, 16), (0x0004000D, 2), (0x00040004, 8)):
            self.assertIn(f"    case 0x{eax:08X}u: return {n}u;", c)
        self.assertNotIn("    case 0x0005000Fu: return 6u;", c)

    def test_orden_pascal(self):
        f = funcion(self.t["monitor/gen_dispatch.c"], "api_viocalls_13")
        # VioWrtCharStr(pchStr, cb, usRow, usColumn, hvio): the first at the highest address.
        self.assertIn("    if (gen_guest_read(args, m, 12u) != 0)", f)
        # Spec H7b, R2: the 16:16 value is kept in f_<p> for gen_raise_exception.
        self.assertIn("    f_pchStr = gen_le_get(m + 8u, 4u);", f)
        self.assertIn("    d_pchStr = gen_monitor_ptr16(f_pchStr, 0, &a[0]);", f)
        self.assertIn("    a[1] = gen_le_get(m + 6u, 2u);", f)
        self.assertIn("    a[4] = gen_le_get(m + 0u, 2u);", f)
        self.assertIn("gen_ptr16_ok(a[0], len_pchStr, d_pchStr)", f)
        self.assertNotIn("gen_ptr_ok(", f)

    def test_salida_ushort(self):
        f = funcion(self.t["monitor/gen_dispatch.c"], "api_viocalls_9")
        self.assertIn("f_pusRow = gen_le_get(m + 6u, 4u);", f)
        self.assertIn("gen_monitor_ptr16(f_pusRow, 1, &a[0])", f)   # an output: writable
        self.assertIn("return gen_raise_exception(3u, 9u, a[0], 1u, f_pusRow);", f)   # Spec H7b, R2
        self.assertIn("    if (rep.w[1] > 0xFFFFu) {", f)
        self.assertIn("    if (gen_guest_write(a[0], &o_pusRow, 2) != 0) {", f)

    def test_tamano_ushort_e4(self):
        f = funcion(self.t["monitor/gen_dispatch.c"], "api_viocalls_24")
        self.assertIn("    v_pcb = 0;\n    if (!gen_ptr16_ok(a[1], 2, d_pcb) || gen_guest_read(a[1], &v_pcb, 2) != 0)", f)

    def test_32_bits_sin_cambios(self):
        f = funcion(self.t["monitor/gen_dispatch.c"], "api_text32_12")
        self.assertIn("    if (gen_guest_read(args, a, sizeof a) != 0)", f)
        self.assertNotIn("gen_monitor_ptr16", f)
        self.assertIn("gen_guest_write(a[0], &o_pusRow, 4)", f)


class Esquema16(unittest.TestCase):
    """Spec H6b, R6: the rules of the pascal16 convention."""

    def rechaza(self, cambios, texto):
        codigo, err, _, _ = generar(*cambios)
        self.assertEqual(codigo, 1, err)
        self.assertIn(texto, err)

    def test_u16_en_un_mapa_de_32_bits(self):
        self.rechaza([("api/text32.toml", '{ name = "fAnsi", type = "u32"', '{ name = "fAnsi", type = "u16"')],
                     "u16 y ptr16 solo van en un mapa pascal16")

    def test_u32_en_un_mapa_pascal16(self):
        self.rechaza([("api/viocalls.toml", '{ name = "usRow",    type = "u16", to = "row" }',
                       '{ name = "usRow",    type = "u32", to = "row" }')], "un mapa pascal16 solo usa u16 y ptr16")

    def test_solo_remote(self):
        self.rechaza([("api/kbdcalls.toml", '\n[[export]]\nordinal = 13\n',
                       '\n[[export]]\nordinal = 30\nname = "KbdOtra"\nkind = "provisional"\n'
                       'source = "prueba"\n\n[[export]]\nordinal = 13\n')],
                     "un mapa pascal16 solo tiene entradas remote")

    def test_convencion_desconocida(self):
        self.rechaza([("api/viocalls.toml", 'convention = "pascal16"', 'convention = "cdecl"')], "dll.convention")

    def test_ushort_sin_range_error(self):
        self.rechaza([("api/viocalls.toml", 'from = "row", range_error = "INTERNAL" }', 'from = "row" }')],
                     "reducir a 16 bits requiere range_error")

    def test_e4_de_4_bytes_en_16_bits(self):
        self.rechaza([("api/viocalls.toml", 'dir = "inout", size = 2,     from = "n"', 'dir = "inout", size = 4,     from = "n"')],
                     "solo uno inout de 2 bytes sin to da el tamaño")


if __name__ == "__main__":
    unittest.main()
