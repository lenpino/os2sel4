"""Tests of the stubgen changes of Spec ST: several I/O ranges and irq are in
test_esquema; here, a u32 scaled towards duration (scale), the reserved
target monitor.yield of a special rule (D-191) and the capacity of the queue
and bank of time (decision 4 of ST), and os2_timer_interval (amendment E1).
Each test starts from valid inputs and changes one thing."""

import unittest

from test_s9 import SERVERS_S9, Base

IDL_DORMIR = """\
[service]
name = "dormir"
id = 20
server = "memory"

[[op]]
name = "por"
id = 1
reply = true
errors = []
in = [
  { name = "d", type = "duration" },
]
"""

API_SLEEP = """\
[dll]
name = "SLEEPDLL"
id = 2

[[export]]
ordinal = 20
name = "TestSleep"
kind = "remote"
op = "dormir.por"
on_bad_pointer = "error"
source = "prueba"
special = [{ param = "msec", value = 0, op = "monitor.yield" }]
params = [
  { name = "msec", type = "u32", to = "d", scale = 1000000 },
]
"""

# A time server with the bank of every possible thread: (64 − 1) × 16 + 5 servers.
SERVERS_TIME = SERVERS_S9.replace("[[boot_task]]", """\
[[server]]
name = "time"
id = 6
elf = "time"
boot_order = 5
priority = 200
clients = ["os2", "native", "server"]
deferred_slots = 1013

[[boot_task]]""")


class Escala(Base):
    def correr_st(self, cambios=None, salida=()):
        extra = {"idl/core/dormir.toml": IDL_DORMIR, "api/sleep.toml": API_SLEEP}
        for nombre, (viejo, nuevo) in (cambios or {}).items():
            self.assertIn(viejo, extra[nombre], "el cambio no se aplica")
            extra[nombre] = extra[nombre].replace(viejo, nuevo, 1)
        return self.correr(extra=extra, salida=salida)

    def rechaza_st(self, mensaje, cambios):
        codigo, err, _ = self.correr_st(cambios)
        self.assertNotEqual(codigo, 0)
        self.assertEqual(err, mensaje)

    def test_valido_y_generado(self):
        codigo, err, gen = self.correr_st(salida=("monitor/gen_dispatch.c", "monitor/gen_dispatch.h"))
        self.assertEqual((codigo, err), (0, ""))
        c = gen["monitor/gen_dispatch.c"]
        self.assertIn("req.w[req.nwords++] = (gen_word_t)a[0] * 1000000u;", c)
        # monitor.yield: local action without IPC, APIRET 0.
        self.assertIn("    if (a[0] == 0x0u) {\n        gen_monitor_yield();\n        return 0;\n    }", c)
        self.assertIn("void gen_monitor_yield(void);", gen["monitor/gen_dispatch.h"])

    def test_duration_sin_scale(self):
        self.rechaza_st("api/sleep.toml:export[20].params[msec].to: «d» es duration: un u32 llega a él solo con scale",
                        {"api/sleep.toml": (", scale = 1000000", "")})

    def test_scale_hacia_u32(self):
        self.rechaza_st("api/sleep.toml:export[20].params[msec].scale: scale va de un parámetro u32 sin tabla a u64, "
                        "duration",
                        {"idl/core/dormir.toml": ('type = "duration"', 'type = "u32"')})

    def test_scale_uno(self):
        self.rechaza_st("api/sleep.toml:export[20].params[msec].scale: 1 fuera del rango 2..4294967297",
                        {"api/sleep.toml": ("scale = 1000000", "scale = 1")})

    def test_scale_desborda(self):
        self.rechaza_st("api/sleep.toml:export[20].params[msec].scale: 4294967298 fuera del rango 2..4294967297",
                        {"api/sleep.toml": ("scale = 1000000", "scale = 4294967298")})

    def test_accion_local_desconocida(self):
        self.rechaza_st("api/sleep.toml:export[20].special[0].op: op «monitor.dormir» no existe",
                        {"api/sleep.toml": ('op = "monitor.yield"', 'op = "monitor.dormir"')})


class CapacidadTime(Base):
    def test_capacidad_justa(self):
        self.assertEqual(self.correr(extra={"idl/servers.toml": SERVERS_TIME})[:2], (0, ""))

    def test_capacidad_insuficiente(self):
        self.rechaza("idl/servers.toml:server[time].deferred_slots: 1012 ranuras para 1013 hilos posibles "
                     "((max_tasks − 1) × max_threads + 5 servidores)",
                     extra={"idl/servers.toml": SERVERS_TIME.replace("deferred_slots = 1013",
                                                                     "deferred_slots = 1012")})

    def test_sin_servidor_time(self):
        # Without a time server there is nothing to check.
        self.assertEqual(self.correr()[:2], (0, ""))


if __name__ == "__main__":
    unittest.main()


class IntervaloOS2(Base):
    """ST amendment E1 (D-215): os2_timer_interval in [limits], the only source
    of QSV_TIMER_INTERVAL and of the period of the tick grid."""

    def test_del_archivo(self):
        _, _, g = self.correr(salida=("include/gen_cspace.h",))
        self.assertIn("#define GEN_OS2_TIMER_INTERVAL 310\n", g["include/gen_cspace.h"])

    def test_otro_valor(self):
        _, _, g = self.correr({"idl/servers.toml": ("os2_timer_interval = 310\n", "os2_timer_interval = 320\n")},
                              salida=("include/gen_cspace.h",))
        self.assertIn("#define GEN_OS2_TIMER_INTERVAL 320\n", g["include/gen_cspace.h"])

    def test_fuera_de_rango(self):
        for v in (0, 10001):
            self.rechaza(f"idl/servers.toml:limits.os2_timer_interval: {v} fuera del rango 1..10000",
                         {"idl/servers.toml": ("os2_timer_interval = 310\n", f"os2_timer_interval = {v}\n")})


IDL_PLAZO = """\
[service]
name = "plazo"
id = 20
server = "memory"

[[op]]
name = "hasta"
id = 1
reply = true
errors = []
in = [
  { name = "until", type = "instant" },
]
"""

API_PLAZO = """\
[dll]
name = "SLEEPDLL"
id = 2

[[export]]
ordinal = 20
name = "TestSleep"
kind = "remote"
op = "plazo.hasta"
on_bad_pointer = "error"
source = "prueba"
special = [{ param = "msec", value = 0, op = "monitor.yield" }]
params = [
  { name = "msec", type = "u32", to = "until", convert = "monitor.tick_deadline" },
]
"""


class Conversion(Base):
    """ST amendment E1 (D-215): the reserved conversion monitor.tick_deadline,
    only in api/, with strict types and alone."""

    def correr_e1(self, cambios=None, salida=()):
        extra = {"idl/core/plazo.toml": IDL_PLAZO, "api/sleep.toml": API_PLAZO}
        for nombre, (viejo, nuevo) in (cambios or {}).items():
            self.assertIn(viejo, extra[nombre], "el cambio no se aplica")
            extra[nombre] = extra[nombre].replace(viejo, nuevo, 1)
        return self.correr(extra=extra, salida=salida)

    def rechaza_e1(self, mensaje, cambios):
        codigo, err, _ = self.correr_e1(cambios)
        self.assertNotEqual(codigo, 0)
        self.assertEqual(err, mensaje)

    def test_valido_y_generado(self):
        codigo, err, gen = self.correr_e1(salida=("monitor/gen_dispatch.c", "monitor/gen_dispatch.h"))
        self.assertEqual((codigo, err), (0, ""))
        c = gen["monitor/gen_dispatch.c"]
        fn = c[c.index("/* SLEEPDLL.20 TestSleep -> plazo.hasta */"):]
        fn = fn[:fn.index("\n}\n")]
        self.assertIn("    gen_word_t w_until;\n", fn)
        conv = ("    if (!gen_monitor_tick_deadline(a[0], &w_until))\n"
                "        return gen_internal_error(2u, 20u, (uint32_t)(OS_INTERNAL));\n")
        self.assertIn(conv, fn)
        # Computed once, after the special rule and before the request.
        self.assertEqual(fn.count("gen_monitor_tick_deadline"), 1)
        self.assertLess(fn.index("gen_monitor_yield"), fn.index(conv))
        self.assertLess(fn.index(conv), fn.index("gen_msg_init"))
        self.assertIn("    req.w[req.nwords++] = w_until;\n", fn)
        self.assertIn("bool gen_monitor_tick_deadline(uint32_t msec, gen_word_t *out);",
                      gen["monitor/gen_dispatch.h"])
        self.assertIn("#include <stdbool.h>", gen["monitor/gen_dispatch.h"])

    def test_conversion_desconocida(self):
        self.rechaza_e1("api/sleep.toml:export[20].params[msec].convert: conversión «monitor.plazo» no existe "
                        "(admitidas: monitor.open_mode, monitor.replace_refusal, monitor.dup_target, monitor.pipe_size, monitor.tick_deadline, monitor.sem_deadline, monitor.file_name, "
                        "monitor.exec_block)",
                        {"api/sleep.toml": ('convert = "monitor.tick_deadline"', 'convert = "monitor.plazo"')})

    def test_con_scale(self):
        self.rechaza_e1("api/sleep.toml:export[20].params[msec].convert: convert no se combina con scale",
                        {"api/sleep.toml": ('convert = "monitor.tick_deadline"',
                                            'convert = "monitor.tick_deadline", scale = 1000000')})

    def test_con_values(self):
        self.rechaza_e1("api/sleep.toml:export[20].params[msec].convert: convert no se combina con values",
                        {"api/sleep.toml": ('convert = "monitor.tick_deadline"',
                                            'convert = "monitor.tick_deadline", values = { tabla = [[1, 1]], '
                                            'else = "ERROR_INVALID_PARAMETER", source = "prueba" }')})

    def test_con_bits(self):
        self.rechaza_e1("api/sleep.toml:export[20].params[msec].convert: convert no se combina con bits",
                        {"api/sleep.toml": ('convert = "monitor.tick_deadline"',
                                            'convert = "monitor.tick_deadline", bits = { tabla = [[0, 0]], '
                                            'source = "prueba" }')})

    def test_sin_to(self):
        self.rechaza_e1("api/sleep.toml:export[20].params[msec].convert: convert va con to (un campo de entrada)",
                        {"api/sleep.toml": ('to = "until", ', '')})

    def test_destino_no_instant(self):
        self.rechaza_e1("api/sleep.toml:export[20].params[msec].convert: monitor.tick_deadline va de un parámetro "
                        "u32 a instant, no de u32 a duration",
                        {"idl/core/plazo.toml": ('type = "instant"', 'type = "duration"')})

    def test_origen_no_u32(self):
        self.rechaza_e1("api/sleep.toml:export[20].params[msec].convert: monitor.tick_deadline va de un parámetro "
                        "u32 a instant, no de i32 a instant",
                        {"api/sleep.toml": ('type = "u32", to', 'type = "i32", to')})

    def test_instant_sin_convert(self):
        self.rechaza_e1("api/sleep.toml:export[20].params[msec].to: «until» es instant y el parámetro u32 no se "
                        "convierte a él",
                        {"api/sleep.toml": (', convert = "monitor.tick_deadline"', "")})

    def test_api_local(self):
        local = ('kind = "remote"\nop = "plazo.hasta"\non_bad_pointer = "error"\nsource = "prueba"\n'
                 'special = [{ param = "msec", value = 0, op = "monitor.yield" }]\n'
                 'params = [\n  { name = "msec", type = "u32", to = "until", ')
        self.rechaza_e1("api/sleep.toml:export[20].params[msec].convert: una API local no lleva convert",
                        {"api/sleep.toml": (local, 'kind = "local"\nimpl = "test_sleep"\nsource = "prueba"\n'
                                                   'params = [\n  { name = "msec", type = "u32", ')})

    def test_rechazada_en_core(self):
        self.rechaza_e1("idl/core/plazo.toml:op[hasta].in[0].convert: clave desconocida",
                        {"idl/core/plazo.toml": ('type = "instant" }',
                                                 'type = "instant", convert = "monitor.tick_deadline" }')})
