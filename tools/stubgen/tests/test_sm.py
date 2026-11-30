"""Tests of the stubgen changes of Spec SM, R1 (D-218): time.alarm, the
CSpace region of the alarm notifications of time, the alarm_client field of the
boot table (the servers that may call the operation) and the hook srv_on_alarm
of every such server of production. They run on the real idl/, api/ and
servers.toml, changing one thing per test."""

import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[3]


def generar(cambio=None, servidores=None):
    """Runs stubgen on a copy of idl/ and api/; returns (code, stderr, files)."""
    with tempfile.TemporaryDirectory() as tmp:
        for d in ("idl", "api"):
            shutil.copytree(RAIZ / d, Path(tmp, d))
        if cambio:
            ruta = Path(tmp, cambio[0])
            texto = ruta.read_text()
            assert cambio[1] in texto, "el cambio no se aplica"
            ruta.write_text(texto.replace(cambio[1], cambio[2], 1))
        r = subprocess.run([sys.executable, str(RAIZ / "tools" / "stubgen" / "stubgen.py"), "--idl", "idl", "--api",
                            "api", "--out", "out"], cwd=tmp, capture_output=True, text=True)
        gen = {}
        if r.returncode == 0:
            for n in ("include/gen_cspace.h", "roottask/gen_boot_table.c", "client/gen_time_client.h",
                      "monitor/gen_dispatch.c"):
                gen[n] = Path(tmp, "out", n).read_text()
    return r.returncode, r.stderr.strip(), gen


class AlarmaTime(unittest.TestCase):
    def test_region_y_cliente(self):
        codigo, err, gen = generar()
        self.assertEqual((codigo, err), (0, ""))
        self.assertIn("#define GEN_SLOT_NOTIFY_ALARM(id) (560 + (id))", gen["include/gen_cspace.h"])
        self.assertIn("gen_time_alarm(", gen["client/gen_time_client.h"])
        # Only the server with personality (the callers of the operation) is a client.
        c = gen["roottask/gen_boot_table.c"]
        bloques = re.findall(r'\.name = "(\w+)",.*?\.alarm_client = (\d)', c, re.S)
        self.assertEqual(sorted(n for n, v in bloques if v == "1"), ["os2"])
        self.assertEqual(len(bloques), 8)   # files since Spec S12, R2; pipes since Spec H7, R4

    def test_sin_acceso_denegado(self):
        codigo, err, _ = generar(("idl/core/time.toml", 'callers = ["personality"]\nerrors = ["ACCESS_DENIED"]',
                                  'callers = ["personality"]\nerrors = []'))
        self.assertNotEqual(codigo, 0)
        self.assertIn("una operación con callers declara ACCESS_DENIED", err)

    def test_sin_callers_no_hay_clientes(self):
        codigo, err, gen = generar(("idl/core/time.toml", 'callers = ["personality"]\nerrors = ["ACCESS_DENIED"]',
                                    'errors = []'))
        self.assertEqual((codigo, err), (0, ""))
        self.assertNotIn(".alarm_client = 1", gen["roottask/gen_boot_table.c"])


class LimiteDeSemaforos(unittest.TestCase):
    """Spec SM, R2 (D-217): os2_max_sems of [limits], required (D-245, 8), in 1..4096 (the HMTX keeps index + 1 in 16 bits)."""

    def test_valor_de_produccion(self):
        codigo, err, gen = generar()
        self.assertEqual((codigo, err), (0, ""))
        self.assertIn("#define GEN_OS2_MAX_SEMS 64", gen["include/gen_cspace.h"])

    def test_valor_propio(self):
        codigo, err, gen = generar(("idl/servers.toml", "os2_max_sems = 64", "os2_max_sems = 8"))
        self.assertEqual((codigo, err), (0, ""))
        self.assertIn("#define GEN_OS2_MAX_SEMS 8", gen["include/gen_cspace.h"])

    def test_sin_la_clave_falla(self):
        codigo, err, _ = generar(("idl/servers.toml", "os2_max_sems = 64", "# sin os2_max_sems"))
        self.assertNotEqual(codigo, 0)
        self.assertEqual(err, "idl/servers.toml:limits.os2_max_sems: falta la clave obligatoria")

    def test_fuera_de_rango(self):
        for valor in ("0", "4097"):
            codigo, err, _ = generar(("idl/servers.toml", "os2_max_sems = 64", f"os2_max_sems = {valor}"))
            self.assertNotEqual(codigo, 0)
            self.assertEqual(err, f"idl/servers.toml:limits.os2_max_sems: {valor} fuera del rango 1..4096")


class PunterosDeSemaforos(unittest.TestCase):
    """Spec SM, R2 (D-248, modifying D-51 as D-172): a bad pointer in DosCreateMutexSem and DosQueryMutexSem raises
    the exception (observed with SEMMTX, variants PNULOC and PNULOQ); DosCloseMutexSem has no pointers."""

    @staticmethod
    def funcion(codigo, ordinal):
        ini = codigo.index(f"static uint32_t api_doscalls_{ordinal}(uint32_t args)")
        return codigo[ini:codigo.index("\n}\n", ini)]

    def test_excepcion(self):
        codigo, err, gen = generar()
        self.assertEqual((codigo, err), (0, ""))
        for ordinal in (331, 336):
            f = self.funcion(gen["monitor/gen_dispatch.c"], ordinal)
            self.assertIn(f"return gen_raise_exception(1u, {ordinal}u, ", f)
            self.assertNotIn("return ERROR_INVALID_ADDRESS;", f)
            self.assertNotIn("return ERROR_INVALID_PARAMETER;", f)

    def test_cierre_sin_punteros(self):
        codigo, err, gen = generar()
        self.assertEqual((codigo, err), (0, ""))
        self.assertNotIn("gen_ptr_ok", self.funcion(gen["monitor/gen_dispatch.c"], 333))


class PlazoDeMutex(unittest.TestCase):
    """Spec SM, R3 (D-218): ulTimeout of DosRequestMutexSem goes through the conversion monitor.sem_deadline."""

    def test_conversion_en_el_despacho(self):
        codigo, err, gen = generar()
        self.assertEqual((codigo, err), (0, ""))
        f = PunterosDeSemaforos.funcion(gen["monitor/gen_dispatch.c"], 334)
        self.assertIn("if (!gen_monitor_sem_deadline(a[1], &w_deadline))", f)
        self.assertEqual(f.count("gen_monitor_sem_deadline"), 1)
        # The request is deferred in the OS/2 server and the release is not.
        self.assertIn("0x0F04u", f)
        self.assertNotIn("gen_monitor_sem_deadline", PunterosDeSemaforos.funcion(gen["monitor/gen_dispatch.c"], 335))

    def test_declaracion(self):
        with tempfile.TemporaryDirectory() as tmp:
            for d in ("idl", "api"):
                shutil.copytree(RAIZ / d, Path(tmp, d))
            subprocess.run([sys.executable, str(RAIZ / "tools" / "stubgen" / "stubgen.py"), "--idl", "idl", "--api",
                            "api", "--out", "out"], cwd=tmp, check=True, capture_output=True, text=True)
            h = Path(tmp, "out", "monitor", "gen_dispatch.h").read_text()
        self.assertIn("bool gen_monitor_sem_deadline(uint32_t ms, gen_word_t *out);", h)

    def test_solo_de_u32_a_instant(self):
        codigo, err, _ = generar(("api/doscalls.toml", 'to = "deadline", convert = "monitor.sem_deadline"',
                                  'to = "hmtx", convert = "monitor.sem_deadline"'))
        self.assertNotEqual(codigo, 0)
        self.assertIn("monitor.sem_deadline va de un parámetro u32 a instant", err)


class GanchoDeAlarma(unittest.TestCase):
    """Every production server that may call time.alarm defines srv_on_alarm
    (the default of lib/srvloop only logs): stubgen cannot see the C of the
    servers, so this test reads it (SM.md, «Modelo», time.alarm)."""

    def test_os2_define_el_gancho(self):
        codigo, err, gen = generar()
        self.assertEqual((codigo, err), (0, ""))
        clientes = [n for n, v in re.findall(r'\.name = "(\w+)",.*?\.alarm_client = (\d)',
                                             gen["roottask/gen_boot_table.c"], re.S) if v == "1"]
        self.assertTrue(clientes)
        for n in clientes:
            fuentes = "".join(p.read_text() for p in (RAIZ / "servers" / n).glob("*.c"))
            self.assertRegex(fuentes, r"(?m)^void srv_on_alarm\(void\)", f"servers/{n} no define srv_on_alarm")


if __name__ == "__main__":
    unittest.main()
