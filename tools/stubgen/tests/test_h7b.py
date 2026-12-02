"""Tests of the stubgen changes of Spec H7b, R1: the wrapper of DosExit (234),
the only one admitted (implementation decision 1), and the private operation
served by the monitor, monitor.context (decision 2). They run on the real
idl/ and api/, changing one thing per test."""

import unittest

from test_h7 import DOSCALLS, generar

EXPORTS = "guest/doscalls_exports.lnk"
STUBS = "guest/doscalls_stubs.asm"
DESPACHO = "monitor/gen_dispatch.c"
DESPACHO_H = "monitor/gen_dispatch.h"
ENVOLTORIO = 'wrapper = "dos_exit_envoltorio"\n'
CONTEXTO = '''params = [
  { name = "pctx", type = "u32" },
]'''


class Envoltorio(unittest.TestCase):
    def test_exporta_el_envoltorio_y_genera_el_stub(self):
        codigo, err, t = generar(leer=(EXPORTS, STUBS, DESPACHO))
        self.assertEqual((codigo, err), (0, ""))
        self.assertIn("export DosExit.234=dos_exit_envoltorio\n", t[EXPORTS])
        self.assertNotIn("export DosExit.234\n", t[EXPORTS])
        # The remote stub is generated as always, with its name, and the monitor dispatches 234.
        self.assertIn("public DosExit\nDosExit proc near", t[STUBS])
        self.assertIn("case 0x000100EAu: return api_doscalls_234(edx);", t[DESPACHO])

    def test_stub_igual_que_sin_envoltorio(self):
        # The remote stub of 234 and its dispatch are generated exactly as without the wrapper:
        # only the export changes (decision 1). That the wrapper jumps to this stub is checked
        # on the linked DLL with the map of wlink (test/lx, entradas_doscalls).
        con = generar(leer=(STUBS, DESPACHO, EXPORTS))
        sin = generar((DOSCALLS, ENVOLTORIO, ""), leer=(STUBS, DESPACHO, EXPORTS))
        self.assertEqual((con[0], sin[0]), (0, 0))

        def bloque(texto, inicio, fin):
            i = texto.index(inicio)
            return texto[i:texto.index(fin, i)]

        self.assertEqual(bloque(con[2][STUBS], "; DOSCALLS.234 ->", "DosExit endp"),
                         bloque(sin[2][STUBS], "; DOSCALLS.234 ->", "DosExit endp"))
        self.assertEqual(con[2][STUBS], sin[2][STUBS])
        self.assertEqual(bloque(con[2][DESPACHO], "static uint32_t api_doscalls_234(", "\n}\n"),
                         bloque(sin[2][DESPACHO], "static uint32_t api_doscalls_234(", "\n}\n"))
        self.assertIn("export DosExit.234\n", sin[2][EXPORTS])
        self.assertEqual(con[2][EXPORTS].replace("export DosExit.234=dos_exit_envoltorio\n", "export DosExit.234\n"),
                         sin[2][EXPORTS])

    def test_envoltorio_en_otra_api(self):
        # DosSleep (229) is remote, but it is not in ENVOLTORIOS.
        codigo, err, _ = generar((DOSCALLS, 'op = "time.wait_until"\n', 'op = "time.wait_until"\nwrapper = "otro"\n'))
        self.assertEqual(codigo, 1)
        self.assertIn("export[229].wrapper", err)
        self.assertIn("solo DOSCALLS.234 admite un envoltorio", err)

    def test_envoltorio_sin_stub_remoto(self):
        # A local entry (454) has no remote stub.
        codigo, err, _ = generar((DOSCALLS, 'impl = "dos_alloc_thread_local_memory"\n',
                                  'impl = "dos_alloc_thread_local_memory"\nwrapper = "otro"\n'))
        self.assertEqual(codigo, 1)
        self.assertIn("wrapper requiere una entrada remote con stub, no local", err)

    def test_envoltorio_en_privada(self):
        codigo, err, _ = generar((DOSCALLS, 'op = "os2proc.xcpt_end"\n', 'op = "os2proc.xcpt_end"\nwrapper = "otro"\n'))
        self.assertEqual(codigo, 1)
        self.assertIn("wrapper requiere una entrada remote con stub, no private", err)

    def test_envoltorio_con_el_nombre_del_stub(self):
        codigo, err, _ = generar((DOSCALLS, ENVOLTORIO, 'wrapper = "DosExit"\n'))
        self.assertEqual(codigo, 1)
        self.assertIn("el envoltorio no puede llamarse como el stub", err)


class AccionDelMonitor(unittest.TestCase):
    def test_despacho_sin_ipc(self):
        codigo, err, t = generar(leer=(DESPACHO, DESPACHO_H, STUBS, EXPORTS))
        self.assertEqual((codigo, err), (0, ""))
        c = t[DESPACHO]
        i = c.index("static uint32_t api_doscalls_65528(uint32_t args)")
        f = c[i:c.index("\n}\n", i)]
        self.assertIn("if (gen_guest_read(args, a, sizeof a) != 0)", f)
        self.assertIn("return gen_monitor_context(a[0]);", f)
        self.assertNotIn("gen_msg", f)
        self.assertIn("case 0x0001FFF8u: return api_doscalls_65528(edx);", c)
        self.assertIn("uint32_t gen_monitor_context(uint32_t pctx);", t[DESPACHO_H])
        # A private ordinal: a stub in the guest, never an export.
        self.assertIn("public DOS_XCPT_CONTEXT", t[STUBS])
        self.assertNotIn("65528", t[EXPORTS])

    def test_parametros_distintos(self):
        codigo, err, _ = generar((DOSCALLS, CONTEXTO, CONTEXTO.replace("pctx", "otro")))
        self.assertEqual(codigo, 1)
        self.assertIn("monitor.context recibe pctx", err)

    def test_parametro_no_u32(self):
        codigo, err, _ = generar((DOSCALLS, CONTEXTO, CONTEXTO.replace('"u32"', '"ptr", dir = "in", size = 4')))
        self.assertEqual(codigo, 1)
        self.assertIn("params[0]", err)

    def test_solo_privada(self):
        # monitor.context is not an operation of the IDL: a remote entry cannot name it.
        codigo, err, _ = generar((DOSCALLS, 'op = "os2proc.max_fh"', 'op = "monitor.context"'))
        self.assertEqual(codigo, 1)
        self.assertIn("op «monitor.context» no existe", err)


if __name__ == "__main__":
    unittest.main()
