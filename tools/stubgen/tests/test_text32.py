"""Tests of the stubgen extensions of Spec H6, R7 (approved at the R7 stop):
structures of the map (E1), the length in their first field (E2), the writing
without data (E3), a size from an inout ptr (E4) and the cut of an input to
its max (E5), on the real map api/text32.toml, changing one thing per test.
The behaviour of the generated dispatch is checked by test/host/test_text32.c."""

import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[3]
MAPA = "api/text32.toml"

# Spec H6, «Subconjunto»: function -> ordinal of os2char2.lib (D-268).
ORDINALES = {
    "VioGetMode": 15, "VioGetCurPos": 12, "VioSetCurPos": 38, "VioWrtTTY": 52, "VioWrtCharStr": 47,
    "VioWrtCellStr": 46, "VioReadCellStr": 25, "VioScrollUp": 34, "VioGetAnsi": 8, "VioSetAnsi": 36,
    "KbdCharIn": 60, "KbdPeek": 65, "KbdFlushBuffer": 61, "KbdGetStatus": 64,
}


def generar(*cambios):
    """Runs stubgen on a copy of idl/ and api/ with replacements in the map;
    returns (code, stderr, gen_dispatch.c, {guest file: text})."""
    with tempfile.TemporaryDirectory() as tmp:
        for d in ("idl", "api"):
            shutil.copytree(RAIZ / d, Path(tmp, d))
        for archivo, viejo, nuevo in cambios:
            ruta = Path(tmp, archivo)
            texto = ruta.read_text()
            assert viejo in texto, f"el cambio no se aplica: {viejo}"
            ruta.write_text(texto.replace(viejo, nuevo, 1))
        r = subprocess.run([sys.executable, str(RAIZ / "tools" / "stubgen" / "stubgen.py"), "--idl", "idl", "--api",
                            "api", "--out", "out"], cwd=tmp, capture_output=True, text=True)
        c, invitado = "", {}
        if r.returncode == 0:
            c = Path(tmp, "out/monitor/gen_dispatch.c").read_text()
            for n in ("text32_stubs.asm", "text32_exports.lnk"):
                invitado[n] = Path(tmp, "out/guest", n).read_text()
    return r.returncode, r.stderr.strip(), c, invitado


def funcion(c, ordinal):
    """Text of the dispatch function of TEXT32.<ordinal> (and its _cuerpo)."""
    m = re.search(rf"/\* TEXT32\.{ordinal} .*?\n}}\n", c, re.S)
    return m.group(0)


def cambio(viejo, nuevo):
    return (MAPA, viejo, nuevo)


class Produccion(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.codigo, cls.err, cls.c, cls.invitado = generar()

    def test_genera(self):
        self.assertEqual((self.codigo, self.err), (0, ""))

    def test_catorce_ordinales(self):
        lnk = self.invitado["text32_exports.lnk"]
        exportadas = dict(re.findall(r"^export (\w+)\.(\d+)$", lnk, re.M))
        self.assertEqual({n: int(o) for n, o in exportadas.items()}, ORDINALES)
        for n, o in ORDINALES.items():
            self.assertIn(f"mov eax,0{(5 << 16) | o:08X}h", self.invitado["text32_stubs.asm"], n)

    def test_handle(self):
        # Only 0 is a valid handle: 436 for VIO, 439 for KBD.
        for n, o in ORDINALES.items():
            esperado = "ERROR_KBD_INVALID_HANDLE" if n.startswith("Kbd") else "ERROR_VIO_INVALID_HANDLE"
            self.assertIn(f"default: return {esperado};", funcion(self.c, o), n)

    def test_excepcion_provisional(self):
        for n, o in ORDINALES.items():
            self.assertIn(f"return gen_raise_exception(5u, {o}u,", funcion(self.c, o), n)

    def test_vio_get_mode_truncate(self):
        f = funcion(self.c, 15)
        self.assertIn("gen_guest_read(a[0], s_pvioModeInfo, 2u)", f)
        self.assertIn("n_pvioModeInfo = 2u;   /* only the size */", f)
        self.assertIn("c_pvioModeInfo = 36u;", f)
        self.assertIn("} else if (l_pvioModeInfo > 36u)\n        n_pvioModeInfo = c_pvioModeInfo = 12u;", f)
        for fin in (36, 32, 28, 24, 20, 16, 14, 13, 12, 10, 8, 6, 4, 3):
            self.assertIn(f"else if (l_pvioModeInfo >= {fin}u)\n        n_pvioModeInfo = c_pvioModeInfo = {fin}u;", f)
        self.assertIn("v = 0x280u;   /* hres */", f)
        self.assertIn("v = 0x190u;   /* vres */", f)
        self.assertIn("v = 0xB8000u;   /* buf_addr */", f)
        self.assertEqual(f.count("v = (uint32_t)rep.w[3];"), 3)   # the three lengths <- buf_bytes

    def test_kbd_get_status_minimum(self):
        f = funcion(self.c, 64)
        error = f.index("return ERROR_KBD_INVALID_LENGTH;")
        self.assertLess(error, f.index("gen_msg_init"))
        self.assertIn("if (l_pkbdinfo < 10u)", f)
        self.assertIn("v = 0x9u;   /* fsMask */", f)
        self.assertIn("v = 0xDu;   /* chTurnAround */", f)

    def test_kbd_absent(self):
        for o, p in ((60, "CharData"), (65, "pkbci")):
            f = funcion(self.c, o)
            self.assertIn("/* absent: present = 0 */", f)
            self.assertIn(f"gen_guest_write(a[0] + 5u, s_{p} + 5u, 1u)", f)
            self.assertIn("case 0x0u: v = 0x40u; break;", f)
            self.assertIn("case 0x1u: v = 0x42u; break;", f)

    def test_vkey_por_scan(self):
        # D-272, 2: VKey from the scan code, 0 for the keys not in the table.
        f = funcion(self.c, 60)
        self.assertIn("case 0x1Cu: v = 0x8u; break;", f)
        self.assertIn("case 0x48u: v = 0x16u; break;", f)
        self.assertIn("case 0x3Bu: v = 0x20u; break;", f)
        self.assertIn("default: v = 0x0u; break;", f)

    # D-317 (b) and (c): the VKey of each key of the table, read from the
    # generated switch of KbdCharIn (60) and KbdPeek (65). The 11 rows of H6
    # (fuentes.md, «VKey en os2char2.dll») keep their value; the 15 keys of H8
    # give exactly the value observed in ArcaOS (R1 of H8, section 8); any
    # other chScan gives 0.
    VKEY_H6 = {0x0E: 0x05, 0x0F: 0x06, 0x1C: 0x08, 0x48: 0x16, 0x50: 0x18, 0x4B: 0x15, 0x4D: 0x17,
               0x3B: 0x20, 0x3C: 0x21, 0x3D: 0x22, 0x3E: 0x23}
    VKEY_H8 = {0x01: 0x0F,                                                  # Esc
               0x3F: 0x24, 0x40: 0x25, 0x41: 0x26, 0x42: 0x27, 0x43: 0x28, 0x44: 0x29,   # F5 to F10
               0x85: 0x2A, 0x86: 0x2B,                                      # F11, F12 (chScan of ArcaOS)
               0x47: 0x14, 0x4F: 0x13, 0x49: 0x11, 0x51: 0x12,              # Home, End, PgUp, PgDn
               0x52: 0x1A, 0x53: 0x1B}                                      # Insert, Del

    def test_vkey_d317(self):
        self.assertEqual(len(self.VKEY_H8), 15)
        self.assertFalse(set(self.VKEY_H6) & set(self.VKEY_H8))   # D-317 (2): no chScan repeated
        for o in (60, 65):
            f = funcion(self.c, o)
            m = re.search(r"switch \(rep\.w\[\d+\]\) \{   /\* VKey <- scan .*?\n(.*?)\n    \}", f, re.S)
            self.assertIsNotNone(m, o)
            casos = {int(s, 16): int(v, 16) for s, v in re.findall(r"case 0x([0-9A-F]+)u: v = 0x([0-9A-F]+)u; break;",
                                                                   m.group(1))}
            self.assertEqual(casos, {**self.VKEY_H6, **self.VKEY_H8}, o)
            self.assertIn("default: v = 0x0u; break;", m.group(1), o)

    def test_kbd_char_in_flag(self):
        f = funcion(self.c, 60)
        self.assertIn("case 0x0u: w_how = 0x1u; break;", f)
        self.assertIn("case 0x1u: w_how = 0x0u; break;", f)
        self.assertIn("case 0x2u: w_how = 0x2u; break;", f)
        self.assertIn("default: return ERROR_KBD_INVALID_IOWAIT;", f)

    def test_read_cell_str_pcb(self):
        f = funcion(self.c, 25)
        lectura = f.index("gen_guest_read(a[1], &v_pcb, 4)")
        self.assertLess(lectura, f.index("cap_pchCellStr = gen_min(gen_min(v_pcb,"))
        self.assertNotIn("ERROR_INVALID_PARAMETER", f)

    def test_truncate_solo_write_chars_y_cells(self):
        for o in (46, 47):
            f = funcion(self.c, o)
            self.assertIn("/* truncate:", f)
            self.assertNotIn("return ERROR_INVALID_PARAMETER;", f)
        # VioWrtTTY goes in chunks (decision B of the IDL of R5), without truncate.
        self.assertNotIn("/* truncate:", funcion(self.c, 52))


class Esquema(unittest.TestCase):
    def falla(self, *cambios, clave):
        codigo, err, _, _ = generar(*cambios)
        self.assertEqual(codigo, 1, err)
        self.assertIn(clave, err)
        return err

    def test_solapamiento(self):
        self.falla(cambio('{ name = "color",          offset = 3,',
                          '{ name = "color",          offset = 2,'), clave="se solapa")

    def test_fuera_de_size(self):
        self.falla(cambio('{ name = "ext_data_addr",  offset = 32,',
                          '{ name = "ext_data_addr",  offset = 34,'), clave="después de size")

    def test_from_y_value(self):
        self.falla(cambio('type = "u32", from = "ms" }', 'type = "u32", from = "ms", value = 1 }'),
                   clave="from o value, no los dos")

    def test_campo_sin_fuente(self):
        self.falla(cambio('type = "u8",  value = 0 },\n  { name = "resv"', 'type = "u8" },\n  { name = "resv"'),
                   clave="un campo lleva from o value")

    def test_reducir_sin_range_error(self):
        self.falla(cambio('from = "scan", range_error = "INTERNAL"', 'from = "scan"'),
                   clave="reducir a u8 requiere range_error")

    def test_value_fuera_del_ancho(self):
        self.falla(cambio('type = "u8",  value = 4 }', 'type = "u8",  value = 256 }'), clave="fields[color].value")

    def test_tabla_con_apiret(self):
        self.falla(cambio('[[0x40, 0], [0x42, 1]], else = "INTERNAL"',
                          '[[0x40, 0], [0x42, 1]], else = "ERROR_KBD_INVALID_IOWAIT"'),
                   clave="else = \"INTERNAL\"")

    def test_tabla_else_value_fuera_del_ancho(self):
        self.falla(cambio('else_value = 0, source = "fuentes.md, «VKey', 'else_value = 0x10000, source = "fuentes.md, «VKey'),
                   clave="else_value")

    def test_tabla_fuera_del_ancho(self):
        self.falla(cambio('[[0x40, 0], [0x42, 1]]', '[[0x140, 0], [0x42, 1]]'), clave="valor fuera de u8")

    def test_from_inexistente(self):
        self.falla(cambio('from = "ms" }', 'from = "msx" }'), clave="«msx» no existe en text.key_read.out")

    def test_longitud_no_primera(self):
        self.falla(cambio('length = { field = "cb", rule = "minimum"', 'length = { field = "fsState", rule = "minimum"'),
                   clave="la longitud es el primer campo")

    def test_over_no_es_fin(self):
        self.falla(cambio('over = 12,', 'over = 11,'), clave="11 no es el final de un campo")

    def test_regla_desconocida(self):
        self.falla(cambio('rule = "minimum"', 'rule = "exact"'), clave="length.rule")

    def test_struct_inexistente(self):
        self.falla(cambio('struct = "KBDINFO" }', 'struct = "KBDINFOX" }'), clave="no existe en este archivo")

    def test_struct_y_size(self):
        self.falla(cambio('struct = "KBDINFO" }', 'struct = "KBDINFO", size = 10 }'), clave="size o struct")

    def test_longitud_exige_inout(self):
        self.falla(cambio('type = "ptr", dir = "inout", struct = "KBDINFO"', 'type = "ptr", dir = "out", struct = "KBDINFO"'),
                   clave="va en un ptr inout")

    def test_sin_longitud_exige_out(self):
        self.falla(cambio('name = "pkbci", type = "ptr", dir = "out"', 'name = "pkbci", type = "ptr", dir = "inout"'),
                   clave="va en un ptr out")

    def test_absent_campo_inexistente(self):
        self.falla(cambio('write = { fbStatus = 0 } } },\n  { name = "hkbd",  type',
                          'write = { fbStat = 0 } } },\n  { name = "hkbd",  type'),
                   clave="«fbStat» no es un campo")

    def test_absent_when_inexistente(self):
        self.falla(cambio('absent = { when = "present"', 'absent = { when = "presente"'), clave="absent.when")

    def test_absent_sin_struct(self):
        self.falla(cambio('{ name = "pfAnsi", type = "ptr", dir = "out", size = 4, from = "on" }',
                          '{ name = "pfAnsi", type = "ptr", dir = "out", size = 4, from = "on", '
                          'absent = { when = "on", write = { x = 0 } } }'),
                   clave="absent solo acompaña a struct")

    def test_size_ptr_no_inout(self):
        self.falla(cambio('{ name = "pcb",        type = "ptr", dir = "inout", size = 4,     from = "n" }',
                          '{ name = "pcb",        type = "ptr", dir = "out", size = 4,     from = "n" }'),
                   clave="solo uno inout de 4 bytes")

    def test_truncate_en_salida(self):
        self.falla(cambio('{ name = "pchCellStr", type = "ptr", dir = "out",   size = "pcb", from = "buf" }',
                          '{ name = "pchCellStr", type = "ptr", dir = "out",   size = "pcb", from = "buf", '
                          'truncate = { source = "x" } }'),
                   clave="truncate solo se admite")

    def test_truncate_sin_source(self):
        self.falla(cambio('to = "buf", truncate = { source =', 'to = "buf", truncate = { fuente ='),
                   clave="truncate")

    def test_struct_sin_uso(self):
        self.falla(cambio('type = "ptr", dir = "inout", struct = "KBDINFO" }', 'type = "ptr", dir = "out", size = 4, from = "state" }'),
                   clave="struct sin uso")


if __name__ == "__main__":
    unittest.main()
