"""Tests of the stubgen changes of Spec H7, R2 (D-290 to D-292): the conversion
monitor.exec_block into the window, the only operation outside core/ with a
window (os2proc.exec_pgm), its second bytes (pObjname) and its explicit
APIRET, `from` with a list of u32 outputs (pRes), the deferred reply without
bytes, and the exemption of the personality from D-223 (2) to (4). They run
on the real idl/ and api/, changing one thing per test."""

import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[3]

OS2PROC = "idl/os2/os2proc.toml"
DOSCALLS = "api/doscalls.toml"
SERVERS = "idl/servers.toml"
FILES_IMPL = 'implements = ["io", "objref", "xfer", "proclife", "files"]'
BLOQUE = '{ name = "block", type = "bytes", max = 16384, window = true }'
PNAME = 'convert = "monitor.exec_block", convert_with = ["pArg", "pEnv"]'
EXIT_FILES = "exit_order = 4               # before memory (D-223)\n"   # 4 since Spec H7, R4 (D-295, 3)
VENTANA_OS2 = "window = true                # only os2proc.exec_pgm"
PRES = 'from = ["code_terminate", "code_result"] },\n  { name = "pName"'


def generar(*cambios, leer=()):
    """Runs stubgen on a copy of idl/ and api/ with replacements; returns (code, stderr, {file: text})."""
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
        textos = {}
        if r.returncode == 0:
            for n in leer:
                textos[n] = Path(tmp, "out", n).read_text()
    return r.returncode, r.stderr.strip(), textos


def funcion(c, nombre):
    i = c.index(f"static uint32_t {nombre}(")
    return c[i:c.index("\n}\n", i)]


# An extra operation of os2proc with a window: the exception names exec_pgm only.
OTRA_CON_VENTANA = """
[[op]]
name = "otra"
id = 40
reply = true
errors = []
in = [
  { name = "buf", type = "bytes", max = 4096, window = true },
]
"""


class Generacion(unittest.TestCase):
    def test_despacho_de_dosexecpgm(self):
        codigo, err, t = generar(leer=("monitor/gen_dispatch.c", "monitor/gen_dispatch.h"))
        self.assertEqual((codigo, err), (0, ""))
        f = funcion(t["monitor/gen_dispatch.c"], "api_doscalls_283")
        self.assertIn("static uint32_t api_doscalls_283(uint32_t args, uint32_t ranura)", f)
        # The block goes whole into the window of the call, read with pArg and pEnv (D-290, 1).
        self.assertIn("motivo = gen_monitor_exec_block(a[6], a[3], a[4], GEN_WINDOW_TASK_PTR(ranura), "
                      "gen_min(16384u, GEN_WINDOW_BYTES), &len_pName);", f)
        self.assertIn("case GEN_MONITOR_EXEC_BLOCK_LARGO: return ERROR_NOT_ENOUGH_MEMORY;", f)
        self.assertIn("case GEN_MONITOR_EXEC_BLOCK_FALLA: return ERROR_INVALID_ADDRESS;", f)
        # The outputs are checkable before the conversion and the request.
        self.assertLess(f.index("gen_guest_check(a[5], 8u, 1)"), f.index("motivo = gen_monitor_exec_block("))
        # One chunk, by the window above the threshold.
        self.assertIn("req.w[1] = via ? len_pName : 0;", f)
        self.assertNotIn("do {", f)
        # The transport answers OK; the APIRET is apiret, one of the declared ones (D-291, 4).
        self.assertIn("if (rep.nwords < 4 || rep.w[0] != 0)", f)
        self.assertIn("switch (rep.w[1]) {", f)
        self.assertIn("case 0: case ERROR_INVALID_FUNCTION: case ERROR_FILE_NOT_FOUND:", f)
        # pObjname with any APIRET, up to cbObjname; pRes only with 0 (D-203).
        objname = f.index("gen_guest_write(a[0], gen_seg_buf(1), cap_pObjname)")
        corte = f.index("    if (ret != 0)\n        return ret;")
        pres = f.index("gen_guest_write(a[5], o_pRes, 8)")
        self.assertLess(objname, corte)
        self.assertLess(corte, pres)
        self.assertIn("cap_pObjname = gen_min(gen_min(a[1], 264u), gen_max_bytes());", f)
        self.assertIn("o_pRes[0] = (uint32_t)rep.w[2];", f)
        self.assertIn("o_pRes[1] = (uint32_t)rep.w[3];", f)
        self.assertNotIn("uint64_t suma;", f)
        self.assertIn("uint32_t gen_monitor_exec_block(uint32_t addr, uint32_t addr2, uint32_t addr3, uint8_t *buf, "
                      "uint32_t cap, uint32_t *len);", t["monitor/gen_dispatch.h"])

    def test_despacho_de_doswaitchild(self):
        codigo, err, t = generar(leer=("monitor/gen_dispatch.c",))
        self.assertEqual((codigo, err), (0, ""))
        f = funcion(t["monitor/gen_dispatch.c"], "api_doscalls_280")
        self.assertIn("o_pres[0] = (uint32_t)rep.w[1];", f)
        self.assertIn("o_pres[1] = (uint32_t)rep.w[2];", f)
        self.assertIn("gen_guest_write(a[2], o_pres, 8)", f)
        self.assertIn("o_ppid = (uint32_t)rep.w[3];", f)

    def test_demux_y_respuesta_diferida(self):
        codigo, err, t = generar(leer=("servers/os2/gen_os2proc_demux.c", "servers/os2/gen_os2proc_demux.h"))
        self.assertEqual((codigo, err), (0, ""))
        h, c = t["servers/os2/gen_os2proc_demux.h"], t["servers/os2/gen_os2proc_demux.c"]
        self.assertIn("uint32_t os2proc_exec_pgm(const struct gen_caller *caller, uint32_t flag, const uint8_t *block, "
                      "uint32_t block_len, uint32_t *apiret, uint32_t *code_terminate, uint32_t *code_result, "
                      "uint8_t *objname, uint32_t objname_cap, uint32_t *objname_len);", h)
        # The deferred reply of EXEC_SYNC carries no objname (D-291, 4).
        self.assertIn("void gen_os2proc_exec_pgm_reply(gen_token_t token, uint32_t st, uint32_t apiret, "
                      "uint32_t code_terminate, uint32_t code_result);", h)
        i = c.index("void gen_os2proc_exec_pgm_reply(")
        self.assertIn("rep.nsegs = 0;", c[i:c.index("\n}\n", i)])
        # The window comes from the badge (D-222).
        self.assertIn("(uint8_t *)GEN_WINDOW_SERVER(caller->pid, caller->tid)", c)


class Excepcion(unittest.TestCase):
    def test_otra_operacion_de_os2_con_ventana_falla(self):
        codigo, err, _ = generar((OS2PROC, "# DosExecPgm (Spec H7, R2;", OTRA_CON_VENTANA + "\n# DosExecPgm (Spec H7, R2;"))
        self.assertEqual(codigo, 1)
        self.assertIn("window solo se admite en core/ (D-222) y en os2proc.exec_pgm (D-290)", err)

    def test_ventana_en_otro_servicio_de_os2_falla(self):
        codigo, err, _ = generar(("idl/os2/os2sys.toml", "[[op]]", OTRA_CON_VENTANA.replace("id = 40", "id = 41")
                                  + "\n[[op]]"))
        self.assertEqual(codigo, 1)
        self.assertIn("window solo se admite en core/", err)

    def test_otro_servidor_con_ventana_sigue_necesitando_xfer(self):
        codigo, err, _ = generar((SERVERS, FILES_IMPL, 'implements = ["io", "objref", "proclife", "files"]'))
        self.assertEqual(codigo, 1)
        self.assertIn("server[files].implements: un servidor con window implementa xfer (D-223)", err)

    def test_otro_servidor_con_ventana_sigue_necesitando_proclife(self):
        codigo, err, _ = generar((SERVERS, FILES_IMPL, 'implements = ["io", "objref", "xfer", "files"]'),
                                 (SERVERS, EXIT_FILES, ""))
        self.assertEqual(codigo, 1)
        self.assertIn("un servidor con window implementa proclife (D-223)", err)

    def test_personalidad_sin_exec_con_ventana_no_esta_exenta(self):
        # Without its window operation, the personality with window = true needs xfer (D-292, 1).
        codigo, err, _ = generar((OS2PROC, BLOQUE, '{ name = "block", type = "bytes", max = 440 }'),
                                 (DOSCALLS, PNAME, 'convert = "monitor.file_name"'))
        self.assertEqual(codigo, 1)

    def test_segundo_bytes_de_entrada_falla(self):
        # The second bytes may only be an output in the message (pObjname).
        codigo, err, _ = generar((OS2PROC, '  { name = "objname",        type = "bytes", max = 264 },\n', ''),
                                 (OS2PROC, BLOQUE, BLOQUE + ',\n  { name = "otro", type = "bytes", max = 64 }'))
        self.assertEqual(codigo, 1)
        self.assertIn("a lo sumo un bytes de salida en el mensaje (D-291, 4)", err)

    def test_tres_bytes_fallan(self):
        codigo, err, _ = generar((OS2PROC, '{ name = "objname",        type = "bytes", max = 264 },',
                                  '{ name = "objname",        type = "bytes", max = 264 },\n'
                                  '  { name = "otro",           type = "bytes", max = 64 },'))
        self.assertEqual(codigo, 1)
        self.assertIn("más de 2 segmentos de bytes", err)

    def test_ventana_de_salida_falla(self):
        codigo, err, _ = generar((OS2PROC, '{ name = "objname",        type = "bytes", max = 264 },',
                                  '{ name = "objname",        type = "bytes", max = 264, window = true, '
                                  'count = "apiret" },'))
        self.assertEqual(codigo, 1)
        self.assertIn("os2proc.exec_pgm lleva un bytes de entrada con window", err)

    def test_en_core_sigue_un_solo_bytes(self):
        # D-224: an operation of core/ with a window keeps exactly one bytes.
        codigo, err, _ = generar(("idl/core/io.toml", "[[op]]\nname = \"write\"",
                                  "[[op]]\nname = \"write\""))
        self.assertEqual(codigo, 0, err)
        codigo, err, _ = generar(("idl/core/io.toml", 'max = 65536, window = true, count = "n" },',
                                  'max = 65536, window = true, count = "n" },\n  { name = "extra", type = "bytes", '
                                  'max = 8 },'))
        self.assertEqual(codigo, 1)
        self.assertIn("una operación con window lleva exactamente un bytes (D-224)", err)

    def test_otra_diferida_con_bytes_de_salida_falla(self):
        codigo, err, _ = generar((OS2PROC, 'name = "wait_child"\nid = 15\nreply = true\ndeferred = true\n',
                                  'name = "wait_child"\nid = 15\nreply = true\ndeferred = true\n'),
                                 (OS2PROC, '  { name = "ended",          type = "u32" },\n]',
                                  '  { name = "ended",          type = "u32" },\n  { name = "x", type = "bytes", '
                                  'max = 8 },\n]'))
        self.assertEqual(codigo, 1)
        self.assertIn("una operación diferida no lleva bytes de salida", err)


class Mapa(unittest.TestCase):
    def test_apiret_solo_en_exec_pgm(self):
        codigo, err, _ = generar((DOSCALLS, 'op = "os2proc.query_module_name"\non_bad_pointer = "error"\n',
                                  'op = "os2proc.query_module_name"\non_bad_pointer = "error"\napiret = "name"\n'))
        self.assertEqual(codigo, 1)
        self.assertIn("apiret solo se admite en os2proc.exec_pgm (D-291, 4)", err)

    def test_apiret_es_una_salida_u32(self):
        codigo, err, _ = generar((DOSCALLS, 'apiret = "apiret"', 'apiret = "objname"'))
        self.assertEqual(codigo, 1)
        self.assertIn("«objname» no es una salida u32", err)

    def test_apiret_no_va_a_un_parametro(self):
        codigo, err, _ = generar((DOSCALLS, PRES, 'from = ["apiret", "code_result"] },\n  { name = "pName"'))
        self.assertEqual(codigo, 1)

    def test_lista_from_con_tamano_distinto(self):
        codigo, err, _ = generar((DOSCALLS, 'type = "ptr", dir = "out", size = 8, from = ["code_terminate"',
                                  'type = "ptr", dir = "out", size = 12, from = ["code_terminate"'))
        self.assertEqual(codigo, 1)
        self.assertIn("una lista from va en un ptr de salida de 4 bytes por salida", err)

    def test_lista_from_de_una_sola_salida(self):
        codigo, err, _ = generar((DOSCALLS, PRES, 'from = ["code_terminate"] },\n  { name = "pName"'))
        self.assertEqual(codigo, 1)
        self.assertIn("una lista from lleva al menos dos salidas distintas", err)

    def test_lista_from_con_bytes(self):
        codigo, err, _ = generar((DOSCALLS, PRES, 'from = ["code_terminate", "objname"] },\n  { name = "pName"'))
        self.assertEqual(codigo, 1)
        self.assertIn("«objname» no es una salida u32", err)

    def test_convert_with_falta(self):
        codigo, err, _ = generar((DOSCALLS, PNAME, 'convert = "monitor.exec_block", convert_with = ["pArg"]'))
        self.assertEqual(codigo, 1)
        self.assertIn("monitor.exec_block lee 2 direcciones más en convert_with", err)

    def test_convert_with_a_un_parametro_enlazado(self):
        codigo, err, _ = generar((DOSCALLS, PNAME, 'convert = "monitor.exec_block", convert_with = ["pArg", '
                                  '"execFlag"]'))
        self.assertEqual(codigo, 1)
        self.assertIn("«execFlag» debe ser un addr sin to, from, tabla ni conversión", err)

    def test_convert_with_inexistente(self):
        codigo, err, _ = generar((DOSCALLS, PNAME, 'convert = "monitor.exec_block", convert_with = ["pArg", '
                                  '"pNada"]'))
        self.assertEqual(codigo, 1)
        self.assertIn("«pNada» no es un parámetro de la API", err)

    def test_convert_with_sin_convert(self):
        codigo, err, _ = generar((DOSCALLS, '{ name = "pArg",      type = "addr" },',
                                  '{ name = "pArg",      type = "addr", convert_with = ["pEnv"] },'))
        self.assertEqual(codigo, 1)
        self.assertIn("convert_with solo acompaña a convert", err)

    def test_exec_block_a_un_bytes_sin_ventana(self):
        codigo, err, _ = generar((OS2PROC, BLOQUE, '{ name = "block", type = "bytes", max = 440 }'),
                                 (SERVERS, VENTANA_OS2, "window = false  #"))
        self.assertEqual(codigo, 1)
        self.assertIn("monitor.exec_block va a un bytes con window, sin fragment", err)

    def test_file_name_sigue_sin_ventana(self):
        errores = ", ".join(f'{m} = "ERROR_FILE_NOT_FOUND"' for m in ("VACIO", "UNIDAD", "RUTA", "COMODIN", "CARACTER",
                                                                      "LARGO", "DIRECTORIO"))
        codigo, err, _ = generar((DOSCALLS, PNAME + ', convert_errors = { LARGO = "ERROR_NOT_ENOUGH_MEMORY" }',
                                  f'convert = "monitor.file_name", convert_errors = {{ {errores} }}'))
        self.assertEqual(codigo, 1)
        self.assertIn("monitor.file_name va a un bytes del mensaje, sin window ni fragment", err)


if __name__ == "__main__":
    unittest.main()
