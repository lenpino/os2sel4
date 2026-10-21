"""Tests of R1 of Spec S9: calls, callers, exit_order, deferred_slots, the
deferred reply, startup_mode, the limits of processes and the table of proc
(D-197 to D-201). Each test starts from valid inputs and changes one thing."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from test_esquema import API_DLL, ERRORS, IDL_IO, IDL_OTRO, IDL_SVC, SERVERS, STATUS, STUBGEN

sys.path.insert(0, str(STUBGEN.parent))
import modelo  # noqa: E402

STATUS_S9 = STATUS + """
[[status]]
name = "ACCESS_DENIED"
value = 4
description = "acceso denegado"

[[status]]
name = "INTERRUPTED"
value = 9
description = "interrumpida"
"""

# memory participates in proclife below proc; os2 (personality) calls proc.
SERVERS_S9 = (SERVERS
              .replace("untyped_pool_percent = 50\n",
                       'untyped_pool_percent = 50\nimplements = ["proclife"]\nexit_order = 1\n')
              .replace("bootfs = true\n", 'bootfs = true\ncalls = ["proc"]\n')
              .replace("[[boot_task]]", """\
[[server]]
name = "proc"
id = 5
elf = "proc"
boot_order = 4
priority = 200
clients = ["native", "server"]
calls = ["memory"]
deferred_slots = 8

[[boot_task]]"""))

IDL_PROCLIFE = """\
[service]
name = "proclife"
id = 13
protocol = true
callers = ["proc"]

[[op]]
name = "exit"
id = 1
reply = true
errors = ["ACCESS_DENIED", "INTERNAL"]
in = [
  { name = "proc", type = "procid" },
]
"""

IDL_COLA = """\
[service]
name = "cola"
id = 12
server = "proc"
callers = ["personality"]

[[op]]
name = "tomar"
id = 1
reply = true
deferred = true
errors = ["ACCESS_DENIED", "QUOTA_EXCEEDED"]
in = [
  { name = "n", type = "u32" },
]
out = [
  { name = "v", type = "u32" },
]

[[op]]
name = "ver"
id = 2
reply = true
errors = ["ACCESS_DENIED"]
"""


class Base(unittest.TestCase):
    def archivos(self, cambios=None, extra=None, quitar=()):
        archivos = {
            "idl/servers.toml": SERVERS_S9,
            "idl/core/status.toml": STATUS_S9,
            "idl/os2/svc.toml": IDL_SVC,
            "idl/core/otro.toml": IDL_OTRO,
            "idl/core/io.toml": IDL_IO,
            "idl/core/proclife.toml": IDL_PROCLIFE,
            "idl/core/cola.toml": IDL_COLA,
            "api/dll.toml": API_DLL,
            "api/errors.toml": ERRORS,
        }
        for nombre, (viejo, nuevo) in (cambios or {}).items():
            self.assertIn(viejo, archivos[nombre], "el cambio no se aplica")
            archivos[nombre] = archivos[nombre].replace(viejo, nuevo, 1)
        archivos.update(extra or {})
        for nombre in quitar:
            del archivos[nombre]
        return archivos

    def correr(self, cambios=None, extra=None, quitar=(), salida=()):
        """Runs stubgen; with `salida`, generates and returns those files too."""
        with tempfile.TemporaryDirectory() as tmp:
            for nombre, texto in self.archivos(cambios, extra, quitar).items():
                ruta = Path(tmp, nombre)
                ruta.parent.mkdir(parents=True, exist_ok=True)
                ruta.write_text(texto)
            args = ["--idl", "idl", "--api", "api"] + (["--out", "out"] if salida else [])
            r = subprocess.run([sys.executable, str(STUBGEN), *args], cwd=tmp, capture_output=True, text=True)
            generados = {n: Path(tmp, "out", n).read_text() for n in salida} if r.returncode == 0 else {}
        return r.returncode, r.stderr.strip(), generados

    def rechaza(self, mensaje, cambios=None, extra=None, quitar=()):
        codigo, err, _ = self.correr(cambios, extra, quitar)
        self.assertNotEqual(codigo, 0)
        self.assertEqual(err, mensaje)


class CallsYCiclo(Base):
    def test_entradas_validas(self):
        self.assertEqual(self.correr()[:2], (0, ""))

    def test_ciclo(self):
        # memory calls os2 and os2 calls proc, which calls memory.
        # The error names the server whose call closes the cycle.
        self.rechaza("idl/servers.toml:server[proc].calls: ciclo en el grafo de llamadas: "
                     "memory → os2 → proc → memory (D-201)",
                     {"idl/servers.toml": ("exit_order = 1\n", 'exit_order = 1\ncalls = ["os2"]\n')})

    def test_ciclo_de_dos(self):
        srv = (SERVERS_S9.replace("exit_order = 1\n", 'exit_order = 1\ncalls = ["console"]\n')
               .replace('implements = ["io"]\n', 'implements = ["io"]\ncalls = ["memory"]\n'))
        self.rechaza("idl/servers.toml:server[console].calls: ciclo en el grafo de llamadas: "
                     "memory → console → memory (D-201)", extra={"idl/servers.toml": srv})

    def test_llamada_a_si_mismo(self):
        self.rechaza("idl/servers.toml:server[proc].calls: un servidor no se llama a sí mismo",
                     {"idl/servers.toml": ('calls = ["memory"]', 'calls = ["memory", "proc"]')})

    def test_llamada_a_un_servidor_inexistente(self):
        self.rechaza("idl/servers.toml:server[proc].calls: «disco» no es un servidor",
                     {"idl/servers.toml": ('calls = ["memory"]', 'calls = ["memory", "disco"]')})

    def test_llamada_repetida(self):
        self.rechaza("idl/servers.toml:server[proc].calls: «memory» repetido",
                     {"idl/servers.toml": ('calls = ["memory"]', 'calls = ["memory", "memory"]')})

    def test_root_en_calls(self):
        self.assertEqual(self.correr({"idl/servers.toml": ('calls = ["memory"]', 'calls = ["root", "memory"]')})[:2],
                         (0, ""))


class Proclife(Base):
    def test_exit_order_sin_proclife(self):
        self.rechaza("idl/servers.toml:server[console].exit_order: exit_order va si y solo si el servidor "
                     "implementa proclife (D-198)",
                     {"idl/servers.toml": ('implements = ["io"]\n', 'implements = ["io"]\nexit_order = 2\n')})

    def test_proclife_sin_exit_order(self):
        self.rechaza("idl/servers.toml:server[memory].exit_order: exit_order va si y solo si el servidor "
                     "implementa proclife (D-198)",
                     {"idl/servers.toml": ("exit_order = 1\n", "")})

    def test_exit_order_duplicado(self):
        self.rechaza("idl/servers.toml:server[console].exit_order: exit_order 1 duplicado (ya en server[memory])",
                     {"idl/servers.toml": ('implements = ["io"]\n', 'implements = ["io", "proclife"]\nexit_order = 1\n')})

    # Spec ST: exit_order admits 0 (time); the absence is None, not 0.
    def test_exit_order_cero(self):
        self.assertEqual(self.correr({"idl/servers.toml": ("exit_order = 1\n", "exit_order = 0\n")})[:2], (0, ""))

    def test_exit_order_negativo(self):
        self.rechaza("idl/servers.toml:server[memory].exit_order: -1 fuera del rango 0..255",
                     {"idl/servers.toml": ("exit_order = 1\n", "exit_order = -1\n")})

    def test_exit_order_256(self):
        self.rechaza("idl/servers.toml:server[memory].exit_order: 256 fuera del rango 0..255",
                     {"idl/servers.toml": ("exit_order = 1\n", "exit_order = 256\n")})

    def test_exit_order_cero_duplicado(self):
        srv = SERVERS_S9.replace("exit_order = 1\n", "exit_order = 0\n").replace(
            'implements = ["io"]\n', 'implements = ["io", "proclife"]\nexit_order = 0\n')
        self.rechaza("idl/servers.toml:server[console].exit_order: exit_order 0 duplicado (ya en server[memory])",
                     extra={"idl/servers.toml": srv})

    def test_participante_que_proc_no_llama(self):
        # With callers = ["proc"], proc must call every implementer.
        self.rechaza("idl/core/proclife.toml:service.callers: «proc» no tiene a «console» en calls (D-201)",
                     {"idl/servers.toml": ('implements = ["io"]\n', 'implements = ["io", "proclife"]\nexit_order = 2\n')})

    def test_participante_fuera_de_proc(self):
        # Without callers the specific check of D-198 remains.
        self.rechaza("idl/servers.toml:server[console].implements: implementa proclife sin estar por debajo de proc "
                     "(D-198)",
                     {"idl/servers.toml": ('implements = ["io"]\n', 'implements = ["io", "proclife"]\nexit_order = 2\n'),
                      "idl/core/proclife.toml": ('callers = ["proc"]\n', "")})

    def test_participante_indirecto(self):
        # Reachable through another server (proc → memory → console) is below proc.
        cambios = {"idl/servers.toml": ('implements = ["io"]\n', 'implements = ["io", "proclife"]\nexit_order = 2\n'),
                   "idl/core/proclife.toml": ('callers = ["proc"]\n', "")}
        srv = SERVERS_S9.replace("exit_order = 1\n", 'exit_order = 1\ncalls = ["console"]\n')
        self.assertEqual(self.correr(cambios, extra={"idl/servers.toml": srv.replace(
            'implements = ["io"]\n', 'implements = ["io", "proclife"]\nexit_order = 2\n')},)[:2], (0, ""))

    def test_sin_servidor_proc(self):
        srv = SERVERS.replace("untyped_pool_percent = 50\n",
                              'untyped_pool_percent = 50\nimplements = ["proclife"]\nexit_order = 1\n')
        self.rechaza("idl/servers.toml:server[memory].implements: implementa proclife sin estar por debajo de proc "
                     "(D-198)",
                     extra={"idl/servers.toml": srv, "idl/core/proclife.toml": IDL_PROCLIFE.replace('callers = ["proc"]\n', "")},
                     quitar=("idl/core/cola.toml",))


class Callers(Base):
    def test_nombre_inexistente(self):
        self.rechaza("idl/core/cola.toml:service.callers: «disco» no es un servidor",
                     {"idl/core/cola.toml": ('callers = ["personality"]', 'callers = ["disco"]')})

    def test_servidor_sin_calls(self):
        self.rechaza("idl/core/cola.toml:service.callers: «memory» no tiene a «proc» en calls (D-201)",
                     {"idl/core/cola.toml": ('callers = ["personality"]', 'callers = ["personality", "memory"]')})

    def test_root_sin_calls(self):
        self.rechaza("idl/core/cola.toml:op[ver].callers: «root» no tiene a «proc» en calls (D-201)",
                     {"idl/core/cola.toml": ('id = 2\nreply = true\n', 'id = 2\nreply = true\ncallers = ["root"]\n')})

    def test_personality_sin_personalidad(self):
        srv = SERVERS_S9.replace("personality = true\n", "")
        self.rechaza("idl/core/cola.toml:service.callers: ningún servidor tiene personality",
                     extra={"idl/servers.toml": srv}, quitar=("idl/os2/svc.toml", "api/dll.toml"))

    def test_sin_access_denied(self):
        self.rechaza("idl/core/cola.toml:op[ver].errors: una operación con callers declara ACCESS_DENIED (D-201)",
                     {"idl/core/cola.toml": ('errors = ["ACCESS_DENIED"]\n', "errors = []\n")})

    def test_redefinicion_por_operacion(self):
        self.assertEqual(self.correr({"idl/core/cola.toml": ('id = 2\nreply = true\n',
                                                             'id = 2\nreply = true\ncallers = ["os2"]\n')})[:2],
                         (0, ""))

    def test_callers_vacio(self):
        self.rechaza("idl/core/cola.toml:service.callers: se esperaba al menos un nombre",
                     {"idl/core/cola.toml": ('callers = ["personality"]', "callers = []")})

    def test_callers_en_os2(self):
        self.rechaza("idl/os2/svc.toml:service.callers: callers solo se admite en core/",
                     {"idl/os2/svc.toml": ('server = "personality"\n', 'server = "personality"\ncallers = ["os2"]\n')})

    def test_callers_de_operacion_en_os2(self):
        self.rechaza("idl/os2/svc.toml:op[1].callers: clave desconocida",
                     {"idl/os2/svc.toml": ('id = 2\nreply = true\n', 'id = 2\nreply = true\ncallers = ["os2"]\n')})


class Diferida(Base):
    def test_sin_banco(self):
        self.rechaza("idl/core/cola.toml:op[tomar].deferred: el servidor «proc» no tiene deferred_slots (D-200)",
                     {"idl/servers.toml": ("deferred_slots = 8\n", "")})

    def test_banco_mayor_que_la_region(self):
        self.rechaza("idl/servers.toml:server[proc].deferred_slots: 1025 fuera del rango 0..1024",
                     {"idl/servers.toml": ("deferred_slots = 8\n", "deferred_slots = 1025\n")})

    def test_sin_respuesta(self):
        self.rechaza("idl/core/cola.toml:op[tomar].deferred: una operación sin respuesta no se difiere",
                     {"idl/core/cola.toml": ("reply = true\ndeferred = true\nerrors = [\"ACCESS_DENIED\", "
                                             "\"QUOTA_EXCEEDED\"]\nin = [\n  { name = \"n\", type = \"u32\" },\n]\n"
                                             "out = [\n  { name = \"v\", type = \"u32\" },\n]\n",
                                             "reply = false\ndeferred = true\nerrors = []\nin = [\n"
                                             "  { name = \"n\", type = \"u32\" },\n]\n")})

    def test_con_bytes_de_salida(self):
        self.rechaza("idl/core/cola.toml:op[tomar].deferred: una operación diferida no lleva bytes de salida",
                     {"idl/core/cola.toml": ('{ name = "v", type = "u32" },', '{ name = "v", type = "bytes", max = 8 },')})

    def test_en_un_protocolo(self):
        self.rechaza("idl/core/proclife.toml:op[exit].deferred: una operación de un protocolo no se difiere",
                     {"idl/core/proclife.toml": ("reply = true\n", "reply = true\ndeferred = true\n")})


class Limites(Base):
    def test_max_procs_mayor_que_max_tasks(self):
        self.rechaza("idl/servers.toml:limits.max_procs: 64 fuera del rango 1..63",
                     {"idl/servers.toml": ("max_tasks = 64\n", "max_tasks = 64\nmax_procs = 64\n")})

    def test_os2_max_procs_mayor_que_max_procs(self):
        self.rechaza("idl/servers.toml:limits.os2_max_procs: 9 fuera del rango 1..8",
                     {"idl/servers.toml": ("max_tasks = 64\n", "max_tasks = 64\nmax_procs = 8\nos2_max_procs = 9\n")})

    def test_valores_por_omision(self):
        _, _, g = self.correr(salida=("include/gen_cspace.h",))
        self.assertIn("#define GEN_MAX_PROCS 63\n", g["include/gen_cspace.h"])
        self.assertIn("#define GEN_OS2_MAX_PROCS 16\n", g["include/gen_cspace.h"])

    def test_omision_acotada_por_max_tasks(self):
        _, _, g = self.correr({"idl/servers.toml": ("max_tasks = 64\n", "max_tasks = 8\n")},
                              salida=("include/gen_cspace.h",))
        self.assertIn("#define GEN_MAX_PROCS 7\n", g["include/gen_cspace.h"])
        self.assertIn("#define GEN_OS2_MAX_PROCS 7\n", g["include/gen_cspace.h"])

    def test_startup_mode_fuera_de_la_personalidad(self):
        self.rechaza("idl/servers.toml:server[proc].startup_mode: startup_mode solo se admite en el servidor con "
                     "personality",
                     {"idl/servers.toml": ("deferred_slots = 8\n", 'deferred_slots = 8\nstartup_mode = "parallel"\n')})

    def test_startup_mode_desconocido(self):
        self.rechaza("idl/servers.toml:server[os2].startup_mode: «todo» no es uno de serial, parallel",
                     {"idl/servers.toml": ("bootfs = true\n", 'bootfs = true\nstartup_mode = "todo"\n')})


class RegionDiferida(unittest.TestCase):
    """The DEFERRED region (fixed, 1024 slots) is part of the common layout and
    of the global overlap check, like POOL (implementation decision of S9)."""

    def servidores(self):
        with tempfile.TemporaryDirectory() as tmp:
            ruta = Path(tmp, "servers.toml")
            ruta.write_text(SERVERS_S9)
            return modelo._cargar_servidores(ruta)

    def test_region_fija_al_final_del_cnode(self):
        regiones = {n: (p, u) for n, p, u in modelo.regiones_cspace(self.servidores())}
        self.assertEqual(regiones["DEFERRED"], (3072, 4095))
        self.assertEqual(regiones["DEFERRED"][1], (1 << modelo.CNODE_BITS) - 1)
        self.assertEqual(modelo.DEFERRED_MAX, 1024)

    def test_entra_en_la_verificacion_de_solapamientos(self):
        srv = self.servidores()
        viejo = modelo.POOL_MAX
        modelo.POOL_MAX = 1025   # POOL would end at 3072, the first slot of DEFERRED
        try:
            with self.assertRaises(modelo.ErrorEsquema) as e:
                modelo._verificar_cspace(srv)
        finally:
            modelo.POOL_MAX = viejo
        self.assertTrue(str(e.exception).endswith(":limits: las regiones POOL y DEFERRED del CSpace se solapan"))

    def test_no_cabe_en_el_cnode(self):
        srv = self.servidores()
        viejo = modelo.DEFERRED_MAX
        modelo.DEFERRED_MAX = 1025
        try:
            with self.assertRaises(modelo.ErrorEsquema) as e:
                modelo._verificar_cspace(srv)
        finally:
            modelo.DEFERRED_MAX = viejo
        self.assertTrue(str(e.exception).endswith(":limits: la región DEFERRED del CSpace no cabe en 4096 ranuras"))


class Generacion(Base):
    SALIDA = ("include/gen_cspace.h", "include/gen_transport.h", "roottask/gen_boot_table.h",
              "servers/proc/gen_proc_table.h", "servers/proc/gen_proc_table.c", "servers/proc/gen_cola_demux.c",
              "servers/proc/gen_cola_demux.h", "servers/memory/gen_proclife_demux.c")

    def test_cspace_y_banco(self):
        _, _, g = self.correr(salida=self.SALIDA)
        h = g["include/gen_cspace.h"]
        self.assertIn("#define GEN_SLOT_DEFERRED(i) (3072 + (i))\n", h)
        self.assertIn("#define GEN_DEFERRED_MAX 1024\n", h)
        self.assertIn("#define GEN_DEFERRED_SLOTS_PROC 8\n", h)
        self.assertIn("#define GEN_DEFERRED_SLOTS_MEMORY 0\n", h)
        self.assertIn("gen_token_t gen_defer_save(const struct gen_caller *caller);", g["include/gen_transport.h"])

    def test_tabla_de_proc(self):
        _, _, g = self.correr(salida=self.SALIDA)
        self.assertIn("#define GEN_PROC_NBOOT 1u\n", g["servers/proc/gen_proc_table.h"])
        self.assertIn("#define GEN_PROCLIFE_N 1u\n", g["servers/proc/gen_proc_table.h"])
        c = g["servers/proc/gen_proc_table.c"]
        self.assertIn('    { "s3test", "s3test", 100 },\n    { 0, 0, 0 },', c)
        self.assertIn("    GEN_SERVER_MEMORY,  /* exit_order 1 */\n    0,", c)

    def test_sin_proc_no_hay_tabla(self):
        codigo, _, _ = self.correr(extra={"idl/servers.toml": SERVERS}, quitar=("idl/core/proclife.toml", "idl/core/cola.toml"),
                                   salida=("include/gen_cspace.h",))
        self.assertEqual(codigo, 0)
        with tempfile.TemporaryDirectory() as tmp:
            for nombre, texto in self.archivos(extra={"idl/servers.toml": SERVERS},
                                               quitar=("idl/core/proclife.toml", "idl/core/cola.toml")).items():
                ruta = Path(tmp, nombre)
                ruta.parent.mkdir(parents=True, exist_ok=True)
                ruta.write_text(texto)
            subprocess.run([sys.executable, str(STUBGEN), "--idl", "idl", "--api", "api", "--out", "out"],
                           cwd=tmp, check=True, capture_output=True)
            self.assertFalse(Path(tmp, "out/servers/proc").exists())

    def test_demux_con_callers_y_diferida(self):
        _, _, g = self.correr(salida=self.SALIDA)
        c = g["servers/proc/gen_cola_demux.c"]
        self.assertIn("if (!(caller->kind == GEN_KIND_SERVER && caller->tid == 0 && (caller->pid == GEN_SERVER_OS2)))\n"
                      "            return responder(req, rep, OS_ACCESS_DENIED, 1);", c)
        self.assertIn("        if (gen_defer_taken())\n            return GEN_DEMUX_NO_REPLY;", c)
        self.assertIn("gen_token_t gen_cola_tomar_defer(const struct gen_caller *caller)\n{\n"
                      "    return gen_defer_save(caller);\n}", c)
        self.assertIn("void gen_cola_tomar_reply(gen_token_t token, enum os_status st, uint32_t v)",
                      g["servers/proc/gen_cola_demux.h"])
        self.assertNotIn("_defer", c[c.index("case 0x0C02u: {"):c.index("default:")])
        self.assertIn("caller->pid == GEN_SERVER_PROC", g["servers/memory/gen_proclife_demux.c"])

    def test_startup_en_paralelo(self):
        _, _, g = self.correr(salida=self.SALIDA)
        self.assertIn("#define GEN_STARTUP_PARALLEL 0u\n", g["roottask/gen_boot_table.h"])
        _, _, g = self.correr({"idl/servers.toml": ("bootfs = true\n", 'bootfs = true\nstartup_mode = "parallel"\n')},
                              salida=self.SALIDA)
        self.assertIn("#define GEN_STARTUP_PARALLEL 1u\n", g["roottask/gen_boot_table.h"])


if __name__ == "__main__":
    unittest.main()
