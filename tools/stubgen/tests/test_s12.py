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
        # Spec H7, R4 (D-296, 2): io.read carries the total and the offset of the chunk too.
        self.assertIn("kal42_ipc_io_read(const struct gen_caller *caller, os_handle_t h, os_size_t total, "
                      "os_size_t chunk_off, uint8_t *buf, uint32_t buf_cap, os_size_t *n);", h)

    def test_demux_valida_el_trozo_dentro_de_la_llamada(self):
        c = caso(self.t["servers/console/gen_io_demux.c"], 0x0901)
        self.assertIn("req->nwords != 4", c)
        # Words: 0 handle, 1 window length, 2 total, 3 offset.
        self.assertIn("req->w[3] > req->w[2]", c)
        self.assertIn("(req->w[1] != 0 ? req->w[1] : (gen_word_t)req->seg_len[0]) > req->w[2] - req->w[3]", c)
        self.assertIn("buf_v, buf_n, os_size(req->w[2]), os_size(req->w[3]), &written);", c)

    def test_monitor_llena_cada_trozo(self):
        c = funcion(self.t["monitor/gen_dispatch.c"], "static uint32_t api_doscalls_282_cuerpo(")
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
        self.assertIn("req->nwords != 4", c)   # h, the window word, total and offset (Spec H7, R4)
        self.assertIn("GEN_WINDOW_SERVER(caller->pid, caller->tid)", c)
        self.assertIn("rep->w[1] = (gen_word_t)os_size_v(n);", c)
        self.assertIn("enum os_status gen_io_read(uint32_t h, void *buf, uint32_t buf_cap, os_size_t *n);",
                      self.t["client/gen_io_client.h"])

    def test_dosread_por_la_ventana(self):
        # R4 maps DosRead to io.read: by the window, with the slot of the call.
        d = self.t["monitor/gen_dispatch.c"]
        self.assertIn("gen_msg_init(&req, 0x0905u);", d)
        self.assertIn("case 0x00010119u: return api_doscalls_281(edx, caller->tid);", d)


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



class DosOpenEnElMapa(unittest.TestCase):
    """DosOpen (273) of api/doscalls.toml (Spec S12, R4; review of the R4 stop)."""

    @classmethod
    def setUpClass(cls):
        codigo, err, t = generar()
        assert (codigo, err) == (0, ""), err
        cls.f = funcion(t["monitor/gen_dispatch.c"], "static uint32_t api_doscalls_273_cuerpo(")

    def test_tablas_antes_del_nombre(self):
        # ArcaOS gives 87 for the modes before it looks at the name.
        f = self.f
        orden = [f.index("switch (a[7])"), f.index("switch (a[5])"), f.index("if ((a[6] & ~0x5F3FFu) != 0)"),
                 f.index("motivo = gen_monitor_file_name(a[0]"), f.index("gen_call(GEN_SERVER_OBJECTS")]
        self.assertEqual(orden, sorted(orden))

    def test_peaop2_nulo(self):
        self.assertIn("    switch (a[7]) {\n    case 0x0u: break;\n    default: return ERROR_INVALID_PARAMETER;", self.f)

    def test_flags_y_modo(self):
        # Spec H7, R1 (D-281): fsOpenFlags to the neutral disposition of objref.open.
        for v, n in ((0x1, 0x1), (0x2, 0x2), (0x10, 0x4), (0x11, 0x5), (0x12, 0x6)):
            self.assertIn(f"case 0x{v:X}u: w_disposition = 0x{n:X}u; break;", self.f)
        self.assertNotIn("case 0x0u: w_disposition", self.f)
        # Bits 10, 11, 17 and 19 to 31 give 87; the rest goes to monitor.open_mode.
        self.assertEqual(0x5F3FF, sum(1 << b for b in list(range(10)) + [12, 13, 14, 15, 16, 18]))
        self.assertIn("if (!gen_monitor_open_mode((uint32_t)w_mode, &w_mode))", self.f)

    def test_motivos_del_nombre(self):
        for motivo, apiret in (("VACIO", "ERROR_FILE_NOT_FOUND"), ("UNIDAD", "ERROR_INVALID_DRIVE"),
                               ("RUTA", "ERROR_PATH_NOT_FOUND"), ("COMODIN", "ERROR_FILE_NOT_FOUND"),
                               ("CARACTER", "ERROR_INVALID_NAME"), ("LARGO", "ERROR_FILENAME_EXCED_RANGE"),
                               ("DIRECTORIO", "ERROR_ACCESS_DENIED"), ("FALLA", "ERROR_INVALID_ADDRESS")):
            self.assertIn(f"case GEN_MONITOR_FILE_NAME_{motivo}: return {apiret};", self.f)

    def test_estados(self):
        for estado, apiret in (("INVALID_ARGUMENT", "ERROR_INVALID_ACCESS"), ("ACCESS_DENIED", "ERROR_ACCESS_DENIED"),
                               ("NOT_FOUND", "ERROR_OPEN_FAILED"), ("ALREADY_EXISTS", "ERROR_OPEN_FAILED"),
                               ("BUSY", "ERROR_SHARING_VIOLATION"), ("NO_MEMORY", "ERROR_DISK_FULL"),
                               ("QUOTA_EXCEEDED", "ERROR_TOO_MANY_OPEN_FILES"), ("NOT_SUPPORTED", "ERROR_PATH_NOT_FOUND")):
            self.assertIn(f"case OS_{estado}: ret = {apiret}; break;", self.f)

    def test_dueno_fijo_y_salidas(self):
        self.assertIn("req.w[req.nwords++] = (gen_word_t)GEN_SERVER_FILES;", self.f)
        # D-124: the HFILE is the index of the handle; the action is copied.
        self.assertIn("o_phf = os_handle_index(os_handle(rep.w[1]));", self.f)
        self.assertIn("o_pulAction = (uint32_t)rep.w[2];", self.f)
        # ulAttribute (a[4]) only gives the attributes that refuse a replacement (D-352, 12).
        self.assertEqual(self.f.count("a[4]"), 1)
        self.assertIn("if (!gen_monitor_replace_refusal(a[4], &w_refuse_attrs))", self.f)


class ComprobacionYHandle(unittest.TestCase):
    """A values table without `to` and a handle output (Spec S12, R4)."""

    def rechaza(self, texto, *cambios):
        codigo, err, _ = con_apertura(*cambios)
        self.assertEqual(codigo, 1, err)
        self.assertIn(texto, err)

    def test_comprobacion_genera(self):
        codigo, err, t = con_apertura(('{ name = "mo", type = "u32", to = "mode" },',
                                       '{ name = "mo", type = "u32", to = "mode" },\n  { name = "ea", type = "u32", '
                                       'values = { tabla = [[0, 0], [7, 7]], else = "ERROR_INVALID_PARAMETER", source = "prueba" } },'))
        self.assertEqual((codigo, err), (0, ""))
        f = funcion(t["monitor/gen_dispatch.c"], "static uint32_t api_doscalls_777(")
        self.assertIn("    switch (a[5]) {\n    case 0x0u: break;\n    case 0x7u: break;\n"
                      "    default: return ERROR_INVALID_PARAMETER;", f)

    def test_comprobacion_con_bits(self):
        self.rechaza("solo una tabla values de un u32", ('{ name = "mo", type = "u32", to = "mode" },',
                     '{ name = "mo", type = "u32", to = "mode" },\n  { name = "ea", type = "u32", '
                     'bits = { tabla = [[0, 0]], else = "ERROR_INVALID_PARAMETER", source = "prueba" } },'))

    def test_comprobacion_con_else_value(self):
        self.rechaza("una tabla de comprobación declara else", ('{ name = "mo", type = "u32", to = "mode" },',
                     '{ name = "mo", type = "u32", to = "mode" },\n  { name = "ea", type = "u32", '
                     'values = { tabla = [[0, 0]], else_value = 1, source = "prueba" } },'))

    def test_comprobacion_repetida(self):
        self.rechaza("0 repetido", ('{ name = "mo", type = "u32", to = "mode" },',
                     '{ name = "mo", type = "u32", to = "mode" },\n  { name = "ea", type = "u32", '
                     'values = { tabla = [[0, 0], [0, 1]], else = "ERROR_INVALID_PARAMETER", source = "prueba" } },'))

    def test_handle_genera_indice(self):
        codigo, err, t = con_apertura(('{ name = "pac",', '{ name = "phf", type = "ptr", dir = "out", size = 4, '
                                                         'from = "h" },\n  { name = "pac",'))
        self.assertEqual((codigo, err), (0, ""))
        f = funcion(t["monitor/gen_dispatch.c"], "static uint32_t api_doscalls_777(")
        self.assertIn("o_phf = os_handle_index(os_handle(rep.w[1]));", f)

    def test_handle_con_tabla(self):
        self.rechaza("un handle sale como su índice", ('{ name = "pac",', '{ name = "phf", type = "ptr", dir = "out", '
                     'size = 4, from = "h", values = { tabla = [[0, 0]], else = "INTERNAL", source = "prueba" } },'
                     '\n  { name = "pac",'))


if __name__ == "__main__":
    unittest.main()


# Spec S12, R4: an export with fixed_server and the conversion monitor.file_name,
# on objects.open. The APIRETs are test values, not those of DosOpen. Since
# Spec H9, H9b R3, objects.open also answers NAME_RANGE, NO_VOLUME and
# CORRUPT, which have no default translation, so the export maps them too;
# since H9c R2, INVALID_NAME and DIRECTORY_FULL as well; since H10b, PATH_NOT_FOUND.
MOTIVOS = ('{ VACIO = "ERROR_FILE_NOT_FOUND", UNIDAD = "ERROR_FILE_NOT_FOUND", RUTA = "ERROR_FILE_NOT_FOUND", '
           'COMODIN = "ERROR_FILE_NOT_FOUND", CARACTER = "ERROR_FILE_NOT_FOUND", LARGO = "ERROR_FILE_NOT_FOUND", DIRECTORIO = "ERROR_FILE_NOT_FOUND" }')
APERTURA = f'''[[export]]
ordinal = 777
name = "Pabrir"
kind = "remote"
op = "objects.open"
on_bad_pointer = "error"
source = "prueba"
fixed_server = {{ owner = "files" }}
status_map = {{ ALREADY_EXISTS = "ERROR_ACCESS_DENIED", BUSY = "ERROR_ACCESS_DENIED", QUOTA_EXCEEDED = "ERROR_ACCESS_DENIED", NAME_RANGE = "ERROR_ACCESS_DENIED", NO_VOLUME = "ERROR_ACCESS_DENIED", CORRUPT = "ERROR_ACCESS_DENIED", INVALID_NAME = "ERROR_ACCESS_DENIED", DIRECTORY_FULL = "ERROR_ACCESS_DENIED", PATH_NOT_FOUND = "ERROR_ACCESS_DENIED" }}
params = [
  {{ name = "psz", type = "addr", to = "name", convert = "monitor.file_name", convert_errors = {MOTIVOS} }},
  {{ name = "pac", type = "ptr", dir = "out", size = 4, from = "action" }},
  {{ name = "cb", type = "u32", to = "cbfile" }},
  {{ name = "fl", type = "u32", to = "disposition" }},
  {{ name = "mo", type = "u32", to = "mode" }},
  {{ name = "re", type = "u32", to = "refuse_attrs" }},
  {{ name = "at", type = "u32", to = "attrs" }},
]

[dll]
name = "DOSCALLS"'''


def con_apertura(*cambios):
    """generar() with APERTURA in api/doscalls.toml, after the changes to it."""
    texto = APERTURA
    for viejo, nuevo in cambios:
        assert viejo in texto, "el cambio no se aplica"
        texto = texto.replace(viejo, nuevo, 1)
    return generar(("api/doscalls.toml", '[dll]\nname = "DOSCALLS"', texto))


class FijoYNombre(unittest.TestCase):
    """fixed_server and the bytes conversion monitor.file_name (Spec S12, R4)."""

    def test_genera(self):
        codigo, err, t = con_apertura()
        self.assertEqual((codigo, err), (0, ""))
        f = funcion(t["monitor/gen_dispatch.c"], "static uint32_t api_doscalls_777(")
        self.assertIn("req.w[req.nwords++] = (gen_word_t)GEN_SERVER_FILES;", f)
        self.assertIn("motivo = gen_monitor_file_name(a[0], gen_seg_buf(0), gen_min(264u, gen_max_bytes()), &len_psz);", f)
        self.assertIn("case GEN_MONITOR_FILE_NAME_FALLA: return ERROR_INVALID_ADDRESS;", f)
        self.assertIn("req.seg_len[0] = len_psz;", f)

    def test_gancho_solo_si_se_usa(self):
        # Without DosOpen, no export uses the conversion: the monitor need not implement it.
        texto = (RAIZ / "api" / "doscalls.toml").read_text()
        inicio = texto.index("[[export]]\nordinal = 273")
        fin = texto.index("\n# DosRead", inicio)
        codigo, err, t = generar(("api/doscalls.toml", texto[inicio:fin], ""))
        self.assertEqual((codigo, err), (0, ""))
        self.assertNotIn("gen_monitor_file_name", t["monitor/gen_dispatch.c"])

    def rechaza(self, texto, *cambios):
        codigo, err, _ = con_apertura(*cambios)
        self.assertEqual(codigo, 1, err)
        self.assertIn(texto, err)

    def test_servidor_de_otra_configuracion(self):
        # A fixed server missing from servers.toml (an image without files): the
        # export is not dispatched, as an unknown ordinal (D-23); the hook stays declared.
        codigo, err, t = con_apertura(('owner = "files"', 'owner = "nadie"'))
        self.assertEqual((codigo, err), (0, ""))
        d = t["monitor/gen_dispatch.c"]
        self.assertNotIn("api_doscalls_777", d)
        self.assertNotIn("0x00010309u", d)
        self.assertIn("api_doscalls_273", d)

    def test_campo_inexistente(self):
        self.rechaza("«dueno» no existe en objects.open.in", ('{ owner = "files" }', '{ dueno = "files" }'))

    def test_campo_no_u32(self):
        self.rechaza("«cbfile» es size, no u32", ('{ owner = "files" }', '{ owner = "files", cbfile = "files" }'))

    def test_campo_fijo_y_enlazado(self):
        self.rechaza("«owner» ya es fixed_server", ('to = "mode"', 'to = "owner"'))

    def test_sin_fijo(self):
        self.rechaza("la entrada «owner» de objects.open no está enlazada", ('fixed_server = { owner = "files" }\n', ''))

    def test_falta_un_motivo(self):
        self.rechaza("falta el APIRET de LARGO", (', LARGO = "ERROR_FILE_NOT_FOUND"', ''))

    def test_motivo_sin_apiret_propio(self):
        # OK and FALLA have no APIRET of the map: OK is success, FALLA is on_bad_pointer.
        self.rechaza("convert_errors", ('{ VACIO', '{ FALLA = "ERROR_FILE_NOT_FOUND", VACIO'))

    def test_sin_convert_errors(self):
        self.rechaza("falta el APIRET de VACIO", (f', convert_errors = {MOTIVOS}', ''))

    def test_convert_errors_sin_conversion_a_bytes(self):
        self.rechaza("convert_errors solo acompaña a una conversión a bytes",
                     ('to = "mode" }', f'to = "mode", convert_errors = {MOTIVOS} }}'))

    def test_desde_u32(self):
        self.rechaza("monitor.file_name va de un parámetro addr a bytes, no de u32 a bytes",
                     ('name = "psz", type = "addr"', 'name = "psz", type = "u32"'))


MAPA = "api/doscalls.toml"
PCB_WRITE = 'from = "written", range_error = "INTERNAL", on_error = { value = 0, status = [5, 109] }'   # 109: Spec H7, R4
PHF = 'from = "h", on_error = { value = 0, status = [5, 12, 110] }'


class EnError(unittest.TestCase):
    """on_error (Spec S12, R5; precision of D-128): a fixed value in an output
    with the listed APIRETs, whatever path produced them."""

    def rechaza(self, texto, *cambios):
        codigo, err, _ = generar(*((MAPA, viejo, nuevo) for viejo, nuevo in cambios))
        self.assertEqual(codigo, 1, err)
        self.assertIn(texto, err)

    def test_produccion(self):
        codigo, err, t = generar()
        self.assertEqual((codigo, err), (0, ""))
        d = t["monitor/gen_dispatch.c"]
        # DosWrite: the body keeps D-128 (outputs only with 0) and the wrapper applies the list.
        cuerpo = funcion(d, "static uint32_t api_doscalls_282_cuerpo(uint32_t args, uint32_t ranura)")
        self.assertIn("    if (ret != 0)\n        return ret;", cuerpo)
        f = funcion(d, "static uint32_t api_doscalls_282(uint32_t args, uint32_t ranura)")
        self.assertIn("uint32_t ret = api_doscalls_282_cuerpo(args, ranura);", f)
        self.assertIn("    case ERROR_ACCESS_DENIED: case ERROR_BROKEN_PIPE:\n        if (gen_guest_read(args + 12u, &dir, 4) != 0)", f)
        self.assertIn("valor = 0x0u;", f)
        self.assertIn("return gen_raise_exception(1u, 282u, dir, 1u, 0u);", f)   # on_bad_pointer = "exception"; a write
        # DosOpen: phf is the second parameter; 487 on a late fault (on_bad_pointer = "error").
        f = funcion(d, "static uint32_t api_doscalls_273(uint32_t args)")
        self.assertIn("    case ERROR_ACCESS_DENIED: case ERROR_INVALID_ACCESS: case ERROR_OPEN_FAILED:", f)
        self.assertIn("gen_guest_read(args + 4u, &dir, 4)", f)
        self.assertIn("return ERROR_INVALID_ADDRESS;", f)
        # DosRead (precision of D-128 of 24 December 2026): pcbActual, the count
        # of the window output, = 0 with 95; pBuffer is not written.
        f = funcion(d, "static uint32_t api_doscalls_281(uint32_t args, uint32_t ranura)")
        self.assertIn("uint32_t ret = api_doscalls_281_cuerpo(args, ranura);", f)
        self.assertIn("    case ERROR_INTERRUPT:\n        if (gen_guest_read(args + 12u, &dir, 4) != 0)", f)
        self.assertNotIn("args + 4u", f)
        # The dispatch table calls the wrapper; an export without on_error has no body.
        self.assertIn("api_doscalls_283(", d)
        self.assertNotIn("api_doscalls_283_cuerpo", d)

    def test_sin_on_error(self):
        codigo, err, t = generar((MAPA, PCB_WRITE, 'from = "written", range_error = "INTERNAL"'))
        self.assertEqual((codigo, err), (0, ""))
        self.assertNotIn("api_doscalls_282_cuerpo", t["monitor/gen_dispatch.c"])

    def test_apiret_inalcanzable(self):
        # 32 is not an APIRET of DosWrite.
        self.rechaza("32 no es un APIRET que pueda dar DosWrite", (PCB_WRITE, PCB_WRITE.replace("[5, 109]", "[5, 109, 32]")))

    def test_apiret_de_otra_via(self):
        # 87 of DosOpen comes from the tables, not from objects.open: it is reachable.
        codigo, err, t = generar((MAPA, PHF, PHF.replace("[5, 12, 110]", "[87]")))
        self.assertEqual((codigo, err), (0, ""))
        self.assertIn("case ERROR_INVALID_PARAMETER:", funcion(t["monitor/gen_dispatch.c"],
                                                                "static uint32_t api_doscalls_273(uint32_t args)"))

    def test_lista_obligatoria(self):
        self.rechaza("la lista de APIRET es obligatoria", (PCB_WRITE, PCB_WRITE.replace("[5, 109]", "[]")))
        self.rechaza("on_error", (PCB_WRITE, PCB_WRITE.replace(", status = [5, 109]", "")))

    def test_repetido(self):
        self.rechaza("5 repetido", (PCB_WRITE, PCB_WRITE.replace("[5, 109]", "[5, 109, 5]")))

    def test_solo_salida_de_4_bytes(self):
        self.rechaza("on_error va en un ptr de salida de 4 bytes con from",
                     ('{ name = "hFile",     type = "u32", to = "h" },',
                      '{ name = "hFile",     type = "u32", to = "h", on_error = { value = 0, status = [5] } },'))

    def test_salida_por_ventana(self):
        # In a window operation on_error goes only on the output with the count
        # (precision of D-128 of 24 December 2026): another 4-byte output of
        # io.read, here a field added for the test, is still rejected, because
        # DosRead writes its buffer chunk by chunk.
        codigo, err, _ = generar(
            ("idl/core/io.toml", '  { name = "n",   type = "size" },\n]\n\n# Right QUERY',
             '  { name = "n",   type = "size" },\n  { name = "extra", type = "u32" },\n]\n\n# Right QUERY'),
            (MAPA, 'from = "n", range_error = "INTERNAL", on_error = { value = 0, status = [95] } },\n]',
             'from = "n", range_error = "INTERNAL", on_error = { value = 0, status = [95] } },\n'
             '  { name = "pulExtra", type = "ptr", dir = "out", size = 4, from = "extra", '
             'on_error = { value = 0, status = [5] } },\n]'))
        self.assertEqual(codigo, 1, err)
        self.assertIn("params[pulExtra].on_error: «pBuffer» se escribe por trozos de la ventana", err)

    def test_otra_salida_da_apiret(self):
        # An output whose range_error is an APIRET is written before that APIRET.
        self.rechaza("«pcbActual» da un APIRET después de escribirse",
                     (PCB_WRITE, 'from = "written", range_error = "ERROR_INVALID_PARAMETER", '
                                 'on_error = { value = 0, status = [5, 109] }'))
