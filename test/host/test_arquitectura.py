"""Tests of the architecture check of N1 (Spec SQ, R4; D-230, D-232): a negative
control for each rule A1 to A7, run with the data of the real
docs/reglas-arquitectura.toml on a small tree written under a temporary
directory, and the behaviour of the exception list (a new finding fails, an
exception without finding fails, an exception without reason fails)."""

import contextlib
import io
import sys
import tempfile
import tomllib
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(RAIZ / "scripts"))
import check_arquitectura as ca  # noqa: E402

REGLAS = RAIZ / "docs" / "reglas-arquitectura.toml"


def regla(id_):
    """The real rule with that id, without its exceptions."""
    for r in tomllib.loads(REGLAS.read_text(encoding="utf-8"))["rule"]:
        if r["id"] == id_:
            return {k: v for k, v in r.items() if k != "exception"}
    raise KeyError(id_)


class Arbol(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.raiz = Path(self._tmp.name)

    def tearDown(self):
        self._tmp.cleanup()

    def pon(self, ruta, texto=""):
        p = self.raiz / ruta
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(texto, encoding="utf-8")

    def hallazgos(self, id_):
        r = regla(id_)
        return ca.CHECKS[r["kind"]](ca.Repo(self.raiz, ["kernel", "out", "docs", ".git"]), r)


class A1CapaKal42(Arbol):
    def test_enlace_directo(self):
        self.pon("servers/memory/CMakeLists.txt", "os2sel4_task(memory SERVER memory memory.c)\n"
                 "target_link_libraries(memory os2sel4_lx)\n")
        self.pon("servers/memory/memory.c")
        self.pon("lib/CMakeLists.txt", "add_library(os2sel4_lx STATIC lx/lx.c)\n")
        self.assertEqual(self.hallazgos("A1"), {("servers/memory/CMakeLists.txt", "memory enlaza os2sel4_lx")})

    def test_enlace_por_una_biblioteca_kal42(self):
        self.pon("lib/CMakeLists.txt", "add_library(kal42_x STATIC x/x.c)\nadd_library(os2sel4_os2mem STATIC m/m.c)\n"
                 "target_link_libraries(kal42_x PUBLIC os2sel4_os2mem)\n")
        self.assertEqual(self.hallazgos("A1"), {("lib/CMakeLists.txt", "kal42_x enlaza os2sel4_os2mem")})

    def test_cabecera_de_la_capa_os2(self):
        self.pon("servers/memory/CMakeLists.txt", "os2sel4_task(memory SERVER memory memory.c)\n"
                 "target_include_directories(memory PRIVATE ${CMAKE_SOURCE_DIR}/lib/os2exec)\n")
        self.pon("servers/memory/memory.c", '#include "internas.h"\n')
        self.pon("lib/os2exec/internas.h")
        self.assertEqual(self.hallazgos("A1"), {("servers/memory/memory.c", "incluye lib/os2exec/internas.h")})

    def test_cabecera_generada_os2(self):
        self.pon("roottask/CMakeLists.txt", "add_executable(roottask main.c)\n")
        self.pon("roottask/main.c", '#include "gen_os2mem_client.h"\n')
        self.assertEqual(self.hallazgos("A1"), {("roottask/main.c", "incluye gen_os2mem_client.h")})

    def test_codigo_limpio_y_comentario(self):
        self.pon("servers/memory/CMakeLists.txt", "os2sel4_task(memory SERVER memory memory.c)\n"
                 "target_link_libraries(memory kal42_sel4arch)\n")
        self.pon("servers/memory/memory.c", '/* #include "gen_os2mem_client.h" */\n#include "mapeo.h"\n')
        self.pon("servers/memory/mapeo.h")
        self.pon("lib/CMakeLists.txt", "add_library(kal42_sel4arch STATIC sel4arch/a.c)\n")
        self.assertEqual(self.hallazgos("A1"), set())


class A2EnlaceDeBibliotecas(Arbol):
    def cmake(self, tarea, biblioteca):
        self.pon("test/x/CMakeLists.txt", f"os2sel4_task({tarea} x.c)\ntarget_link_libraries({tarea} {biblioteca})\n")

    def test_biblioteca_os2_en_una_tarea_no_declarada(self):
        self.cmake("xtest", "os2sel4_os2mem")
        self.assertEqual(self.hallazgos("A2"), {("test/x/CMakeLists.txt", "xtest enlaza os2sel4_os2mem")})

    def test_guestmem_fuera_del_monitor(self):
        self.cmake("os2", "os2sel4_guestmem")
        self.assertEqual(self.hallazgos("A2"), {("test/x/CMakeLists.txt", "os2 enlaza os2sel4_guestmem")})

    def test_enlaces_autorizados(self):
        self.pon("test/x/CMakeLists.txt", "os2sel4_task(os2 x.c)\ntarget_link_libraries(os2 os2sel4_lx os2sel4_os2tick)\n"
                 "os2sel4_task(monitor m.c)\ntarget_link_libraries(monitor os2sel4_guestmem os2sel4_os2tick)\n")
        self.assertEqual(self.hallazgos("A2"), set())


class SimbolosDeSeL4(Arbol):
    def test_a3_primitiva_de_ipc_fuera_de_la_lista(self):
        self.pon("servers/time/time.c", "void f(void) { seL4_Call(1, 2); seL4_NBRecv(1, 0); }\n")
        self.assertEqual(self.hallazgos("A3"), {("servers/time/time.c", "seL4_Call"), ("servers/time/time.c", "seL4_NBRecv")})

    def test_a3_modulos_autorizados_y_texto_inerte(self):
        self.pon("lib/transport-sel4/call.c", "void f(void) { seL4_Call(1, 2); }\n")
        self.pon("roottask/servicio.c", "void f(void) { seL4_ReplyRecv(1, 2, 0); }\n")
        self.pon("servers/memory/memory.c", '/* seL4_Call */ // seL4_Send\nconst char *s = "seL4_Recv"; int seL4_Calls;\n')
        self.assertEqual(self.hallazgos("A3"), set())

    def test_a4_retype_fuera_de_roottask_y_memory(self):
        self.pon("servers/proc/proc.c", "void f(void) { seL4_Untyped_Retype(1); }\n")
        self.pon("servers/memory/objetos.c", "void f(void) { seL4_Untyped_Retype(1); }\n")
        self.pon("roottask/alloc.c", "void f(void) { seL4_Untyped_Retype(1); }\n")
        self.assertEqual(self.hallazgos("A4"), {("servers/proc/proc.c", "seL4_Untyped_Retype")})

    def test_a5_vmenter_y_vmcs_fuera_del_monitor(self):
        self.pon("servers/os2/os2.c", "void f(void) { seL4_VMEnter(0); seL4_X86_VCPU_WriteVMCS(1, 2, 3); }\n")
        self.pon("monitor/monitor.c", "void f(void) { seL4_VMEnter(0); seL4_X86_VCPU_ReadVMCS(1, 2); }\n")
        self.assertEqual(self.hallazgos("A5"), {("servers/os2/os2.c", "seL4_VMEnter"),
                                               ("servers/os2/os2.c", "seL4_X86_VCPU_WriteVMCS")})


    def test_a3_seL4_Signal_cuenta_como_primitiva(self):
        self.pon("servers/console/console.c", "void f(void) { seL4_Signal(1); }\n")
        self.assertEqual(self.hallazgos("A3"), {("servers/console/console.c", "seL4_Signal")})


MONITOR = """\
static void paginar(void) { void *p = (void *)(kal42_boot()->guest_window + 4); paginacion_llenar(p); }
static void preparar(void) { void *g = (void *)(kal42_boot()->guest_window + 8); gdt_llenar(g); }
"""


class A8VentanaDelInvitado(Arbol):
    def test_uso_en_otra_funcion_del_monitor(self):
        self.pon("monitor/monitor.c", MONITOR + "static void leer(void) { char c = *(char *)(KAL42_GUEST_WINDOW + 4); }\n")
        self.assertEqual(self.hallazgos("A8.1"), {("monitor/monitor.c", "KAL42_GUEST_WINDOW en leer")})

    def test_uso_en_otro_archivo_del_monitor(self):
        self.pon("monitor/salidas.c", "void f(void) { char *p = (char *)kal42_boot()->guest_window; }\n")
        self.assertEqual(self.hallazgos("A8.1"), {("monitor/salidas.c", "guest_window en f")})

    def test_uso_fuera_de_funciones(self):
        self.pon("monitor/monitor.c", MONITOR + "#define VENTANA KAL42_GUEST_WINDOW\n")
        self.assertEqual(self.hallazgos("A8.1"), {("monitor/monitor.c", "KAL42_GUEST_WINDOW en <fuera de funciones>")})

    def test_funciones_autorizadas_y_comentarios(self):
        self.pon("monitor/monitor.c", MONITOR + "/* guest_window and KAL42_GUEST_WINDOW */\n"
                 "static void leer(void) { /* KAL42_GUEST_WINDOW */ const char *s = \"guest_window\"; }\n")
        self.assertEqual(self.hallazgos("A8.1"), set())

    def test_a8_2_escritor_llamado_desde_otra_funcion(self):
        self.pon("monitor/monitor.c", MONITOR + "static void otra(void) { gdt_llenar(0); }\n")
        self.pon("monitor/gdt.c", "void gdt_llenar(void *g) { }\n")
        self.assertEqual(self.hallazgos("A8.2"), {("monitor/monitor.c", "gdt_llenar en otra")})

    def test_a8_2_llamadas_autorizadas(self):
        self.pon("monitor/monitor.c", MONITOR)
        self.pon("monitor/paginacion.c", "int paginacion_llenar(void *p) { return 0; }\n")
        self.assertEqual(self.hallazgos("A8.2"), set())


class A6IdlCore(Arbol):
    def test_referencia_a_os2(self):
        self.pon("idl/core/vm.toml", '[service]\nname = "vm"\n[[op]]\nname = "x"\nin = [{ name = "a", type = "os2_handle" }]\n')
        self.assertEqual(self.hallazgos("A6"), {("idl/core/vm.toml", "referencia «os2_handle»")})

    def test_comentario_y_nombres_neutros(self):
        self.pon("idl/core/vm.toml", '# Used by OS/2 and os2 processes.\n[service]\nname = "vm"\n')
        self.pon("idl/os2/os2mem.toml", '[service]\nname = "os2mem"\n')
        self.assertEqual(self.hallazgos("A6"), set())


class A7CabecerasDeServidores(Arbol):
    def test_cabecera_privada_de_otro_servidor_por_directorio_de_inclusion(self):
        self.pon("servers/proc/CMakeLists.txt", "os2sel4_task(proc SERVER proc proc.c)\n"
                 "target_include_directories(proc PRIVATE ${CMAKE_SOURCE_DIR}/servers/memory)\n")
        self.pon("servers/proc/proc.c", '#include "mapeo.h"\n')
        self.pon("servers/memory/mapeo.h")
        self.assertEqual(self.hallazgos("A7"), {("servers/proc/proc.c", "incluye servers/memory/mapeo.h")})

    def test_cabecera_privada_por_ruta_relativa(self):
        self.pon("servers/proc/proc.c", '#include "../memory/mapeo.h"\n')
        self.pon("servers/memory/mapeo.h")
        self.assertEqual(self.hallazgos("A7"), {("servers/proc/proc.c", "incluye servers/memory/mapeo.h")})

    def test_cabecera_propia_con_el_mismo_nombre_que_la_de_otro(self):
        self.pon("servers/memory/memory.c", '#include "arch.h"\n')
        self.pon("servers/memory/arch.h")
        self.pon("servers/time/arch.h")
        self.assertEqual(self.hallazgos("A7"), set())


class Excepciones(Arbol):
    REGLAS = """\
exclude = ["out"]
[[rule]]
id = "A4"
kind = "symbols"
symbols = '\\bseL4_Untyped_Retype\\b'
allowed = ["roottask"]
%s
"""
    EXCEPCION = """
  [[rule.exception]]
  file = "servers/proc/proc.c"
  detail = "seL4_Untyped_Retype"
  reason = "%s"
"""

    def corre(self, excepcion=""):
        self.pon("servers/proc/proc.c", "void f(void) { seL4_Untyped_Retype(1); }\n")
        self.pon("reglas.toml", self.REGLAS % excepcion)
        salida = io.StringIO()
        with contextlib.redirect_stdout(salida):
            codigo = ca.main(["x", "check", str(self.raiz / "reglas.toml"), str(self.raiz / "out/detalle.txt"), str(self.raiz)])
        return codigo, salida.getvalue()

    def test_hallazgo_nuevo_falla(self):
        codigo, salida = self.corre()
        self.assertEqual(codigo, 1)
        self.assertIn("A4: nuevo servers/proc/proc.c: seL4_Untyped_Retype", salida)
        self.assertIn("NUEVO", (self.raiz / "out/detalle.txt").read_text())

    def test_excepcion_justificada_pasa_con_una_sola_linea(self):
        codigo, salida = self.corre(self.EXCEPCION % "es una prueba")
        self.assertEqual((codigo, salida), (0, "arquitectura: ok, 0 nuevos, 1 excepciones\n"))

    def test_excepcion_sin_hallazgo_falla(self):
        self.pon("servers/proc/proc.c", "void f(void) { }\n")
        self.pon("reglas.toml", self.REGLAS % (self.EXCEPCION % "ya no hace falta"))
        salida = io.StringIO()
        with contextlib.redirect_stdout(salida):
            codigo = ca.main(["x", "check", str(self.raiz / "reglas.toml"), "", str(self.raiz)])
        self.assertEqual(codigo, 1)
        self.assertIn("excepción obsoleta", salida.getvalue())

    def test_excepcion_sin_justificacion_falla(self):
        for razon in ("", "   "):
            with self.subTest(razon):
                codigo, salida = self.corre(self.EXCEPCION % razon)
                self.assertEqual(codigo, 1)
                self.assertIn("sin archivo, detalle o justificación", salida)

    def test_tipo_de_regla_desconocido_falla(self):
        self.pon("reglas.toml", 'exclude = []\n[[rule]]\nid = "A9"\nkind = "otro"\n')
        _, errores = ca.read_rules(self.raiz / "reglas.toml")
        self.assertEqual(len(errores), 1)


class ArchivoReal(unittest.TestCase):
    def test_todas_las_excepciones_reales_tienen_justificacion(self):
        _, errores = ca.read_rules(REGLAS)
        self.assertEqual(errores, [])

    def test_estan_las_reglas_aprobadas(self):
        ids = [r["id"] for r in tomllib.loads(REGLAS.read_text(encoding="utf-8"))["rule"]]
        self.assertEqual(ids, ["A1", "A2", "A3", "A4", "A5", "A6", "A7", "A8.1", "A8.2"])


if __name__ == "__main__":
    unittest.main()
