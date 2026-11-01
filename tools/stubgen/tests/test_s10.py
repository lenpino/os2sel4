"""Tests of the stubgen changes of Spec S10 (R4; D-211): the [memory_policy]
section of servers.toml (syntax, rejections and the generated GEN_POLICY_*
values). Each test starts from valid inputs and changes one thing."""

import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from test_s9 import SERVERS_S9, Base

RAIZ = Path(__file__).resolve().parents[3]

ARCHIVO = "idl/servers.toml"
POLITICA = """\
[memory_policy]
critical_reserve = { percent = 12 }
space_quota = { percent = 25 }
critical_slots = { percent = 12 }

[root]"""
SERVERS_POLITICA = SERVERS_S9.replace("[root]", POLITICA, 1)


class Politica(Base):
    def archivos(self, cambios=None, extra=None, quitar=()):
        archivos = super().archivos(None, extra, quitar)
        archivos[ARCHIVO] = SERVERS_POLITICA
        for nombre, (viejo, nuevo) in (cambios or {}).items():
            self.assertIn(viejo, archivos[nombre], "el cambio no se aplica")
            archivos[nombre] = archivos[nombre].replace(viejo, nuevo, 1)
        return archivos

    def generado(self, cambios=None):
        codigo, err, gen = self.correr(cambios, salida=("include/gen_cspace.h",))
        self.assertEqual((codigo, err), (0, ""))
        return gen["include/gen_cspace.h"]

    def politica(self, viejo, nuevo):
        return {ARCHIVO: (viejo, nuevo)}

    def test_valores_por_omision(self):
        # Without the section, the initial values of experimentation (D-211).
        codigo, err, gen = Base.correr(self, salida=("include/gen_cspace.h",))
        self.assertEqual((codigo, err), (0, ""))
        h = gen["include/gen_cspace.h"]
        self.assertIn("#define GEN_POLICY_CRITICAL_PERCENT 12\n", h)
        self.assertIn("#define GEN_POLICY_QUOTA_PERCENT 25\n", h)
        self.assertIn("#define GEN_POLICY_SLOTS_PERCENT 12\n", h)

    def test_tres_formas(self):
        h = self.generado(self.politica("critical_reserve = { percent = 12 }",
                                        "critical_reserve = { percent = 10, min = 4096, max = 1048576 }"))
        self.assertIn("#define GEN_POLICY_CRITICAL_PERCENT 10\n", h)
        self.assertIn("#define GEN_POLICY_CRITICAL_MIN 4096ull\n", h)
        self.assertIn("#define GEN_POLICY_CRITICAL_MAX 0x100000ull\n", h)
        self.assertIn("#define GEN_POLICY_QUOTA_MAX 0xffffffffffffffffull\n", h)
        h = self.generado(self.politica("space_quota = { percent = 25 }", "space_quota = { bytes = 32768 }"))
        self.assertIn("#define GEN_POLICY_QUOTA_PERCENT 0\n", h)
        self.assertIn("#define GEN_POLICY_QUOTA_MIN 32768ull\n", h)
        self.assertIn("#define GEN_POLICY_QUOTA_MAX 0x8000ull\n", h)
        h = self.generado(self.politica("critical_slots = { percent = 12 }", "critical_slots = { slots = 1000 }"))
        self.assertIn("#define GEN_POLICY_SLOTS_MIN 1000ull\n", h)

    def test_presupuesto_opcional(self):
        h = self.generado(self.politica("space_quota = { percent = 25 }\n", ""))
        self.assertIn("#define GEN_POLICY_QUOTA_PERCENT 25\n", h)

    def test_rechazos(self):
        casos = [
            ("critical_reserve = { percent = 12 }", "critical_reserve = { percent = 0 }",
             "memory_policy.critical_reserve.percent: 0 fuera del rango 1..100"),
            ("critical_reserve = { percent = 12 }", "critical_reserve = { percent = 101 }",
             "memory_policy.critical_reserve.percent: 101 fuera del rango 1..100"),
            ("critical_reserve = { percent = 12 }", "critical_reserve = { bytes = 1000 }",
             "memory_policy.critical_reserve.bytes: 1000 fuera del rango 4096..1099511627776"),
            ("critical_reserve = { percent = 12 }", "critical_reserve = { bytes = 5000 }",
             "memory_policy.critical_reserve.bytes: 5000 no es múltiplo de 4096 (páginas enteras)"),
            ("critical_reserve = { percent = 12 }", "critical_reserve = { percent = 12, min = 8192 }",
             "memory_policy.critical_reserve: se esperaba { percent }, { bytes } o { percent, min, max }"),
            ("critical_reserve = { percent = 12 }", "critical_reserve = { percent = 12, min = 8192, max = 4096 }",
             "memory_policy.critical_reserve.min: min 8192 mayor que max 4096"),
            ("critical_slots = { percent = 12 }", "critical_slots = { bytes = 4096 }",
             "memory_policy.critical_slots: se esperaba { percent }, { slots } o { percent, min, max }"),
            ("space_quota = { percent = 25 }", "space_quota = { slots = 10 }",
             "memory_policy.space_quota: se esperaba { percent }, { bytes } o { percent, min, max }"),
            ("space_quota = { percent = 25 }", "space_quota = 25",
             "memory_policy.space_quota: se esperaba una tabla"),
            ("space_quota = { percent = 25 }", "shared_rest = { percent = 63 }",
             "memory_policy.shared_rest: clave desconocida"),
        ]
        for viejo, nuevo, mensaje in casos:
            with self.subTest(nuevo):
                self.rechaza(f"{ARCHIVO}:{mensaje}", self.politica(viejo, nuevo))


if __name__ == "__main__":
    unittest.main()


class TramosR5b(unittest.TestCase):
    """Spec S10, R5b (D-213; accepted implementation decision): the epoch spans
    live in lib/guestmem, one per gen_guest_check, gen_guest_read and
    gen_guest_write. The generated dispatch of the monitor must therefore reach
    guest memory only through those three functions: no host window, page map,
    epoch page nor pointer made from a guest address."""

    PROHIBIDOS = ("KAL42_GUEST_WINDOW", "KAL42_PAGE_MAP", "KAL42_EPOCH", "kal42_boot", "epoch_", "guestmem_",
                  "uintptr_t")
    PUNTERO = re.compile(r"\(\s*(?:const\s+|volatile\s+)*(?:u?int\d+_t|void|char|gen_word_t)\s*\*+\s*\)")

    def test_solo_gen_guest(self):
        with tempfile.TemporaryDirectory() as tmp:
            subprocess.run([sys.executable, str(RAIZ / "tools" / "stubgen" / "stubgen.py"), "--idl", "idl", "--api",
                            "api", "--out", tmp], check=True, cwd=RAIZ)
            fuentes = sorted(Path(tmp, "monitor").glob("*.[ch]"))
            self.assertTrue(fuentes)
            texto = {f.name: f.read_text() for f in fuentes}
        codigo = texto["gen_dispatch.c"]
        for funcion in ("gen_guest_check(", "gen_guest_read(", "gen_guest_write("):
            self.assertIn(funcion, codigo)
        for nombre, t in texto.items():
            for prohibido in self.PROHIBIDOS:
                self.assertNotIn(prohibido, t, f"{nombre}: {prohibido}")
            self.assertEqual(self.PUNTERO.findall(t), [], nombre)


class BadPointerErrorR6b(unittest.TestCase):
    """Spec S10, R6b (D-237, (b)): bad_pointer_error chooses the APIRET of
    on_bad_pointer = "error"; DosQueryMem gives 87 for a NULL or invalid pcb
    or pFlag, and the other APIs keep ERROR_INVALID_ADDRESS (D-51)."""

    def generar(self, cambio=None):
        with tempfile.TemporaryDirectory() as tmp:
            for d in ("idl", "api"):
                shutil.copytree(RAIZ / d, Path(tmp, d))
            if cambio:
                ruta = Path(tmp, "api", "doscalls.toml")
                texto = ruta.read_text()
                self.assertIn(cambio[0], texto, "el cambio no se aplica")
                ruta.write_text(texto.replace(cambio[0], cambio[1], 1))
            r = subprocess.run([sys.executable, str(RAIZ / "tools" / "stubgen" / "stubgen.py"), "--idl", "idl",
                                "--api", "api", "--out", "out"], cwd=tmp, capture_output=True, text=True)
            codigo = Path(tmp, "out", "monitor", "gen_dispatch.c").read_text() if r.returncode == 0 else ""
        return r.returncode, r.stderr.strip(), codigo

    @staticmethod
    def funcion(codigo, ordinal):
        ini = codigo.index(f"static uint32_t api_doscalls_{ordinal}(uint32_t args)")
        return codigo[ini:codigo.index("\n}\n", ini)]

    def test_codigo(self):
        codigo, err, texto = self.generar()
        self.assertEqual((codigo, err), (0, ""))
        query = self.funcion(texto, 306)
        self.assertNotIn("return ERROR_INVALID_ADDRESS;", query)
        self.assertEqual(query.count("return ERROR_INVALID_PARAMETER;"), 8)
        alloc = self.funcion(texto, 299)
        self.assertIn("return ERROR_INVALID_ADDRESS;", alloc)

    def test_rechazos(self):
        viejo = 'on_bad_pointer = "error"\nbad_pointer_error = "ERROR_INVALID_PARAMETER"'
        codigo, err, _ = self.generar((viejo, 'on_bad_pointer = "exception"\nbad_pointer_error = "ERROR_INVALID_PARAMETER"'))
        self.assertNotEqual(codigo, 0)
        self.assertIn("bad_pointer_error solo se admite con on_bad_pointer", err)
        codigo, err, _ = self.generar((viejo, 'on_bad_pointer = "error"\nbad_pointer_error = "ERROR_NO_EXISTE"'))
        self.assertNotEqual(codigo, 0)
        self.assertIn("bad_pointer_error", err)


class BancoPersonalidadR8(unittest.TestCase):
    """Spec S10, R8 (D-209): stubgen computes the bank of deferred replies of
    the personality as os2_max_procs × (max_threads − 1), checks it against
    the DEFERRED region and rejects a hand value; a deferred operation of
    idl/os2/ replies with an APIRET."""

    def generar(self, cambio=None):
        with tempfile.TemporaryDirectory() as tmp:
            for d in ("idl", "api"):
                shutil.copytree(RAIZ / d, Path(tmp, d))
            if cambio:
                ruta = Path(tmp, "idl", "servers.toml")
                texto = ruta.read_text()
                self.assertIn(cambio[0], texto, "el cambio no se aplica")
                ruta.write_text(texto.replace(cambio[0], cambio[1], 1))
            r = subprocess.run([sys.executable, str(RAIZ / "tools" / "stubgen" / "stubgen.py"), "--idl", "idl",
                                "--api", "api", "--out", "out"], cwd=tmp, capture_output=True, text=True)
            leer = (lambda f: Path(tmp, "out", f).read_text()) if r.returncode == 0 else (lambda f: "")
            return r.returncode, r.stderr.strip(), leer("include/gen_cspace.h"), leer("servers/os2/gen_os2proc_demux.h")

    def test_banco_calculado(self):
        codigo, err, cspace, demux = self.generar()
        self.assertEqual((codigo, err), (0, ""))
        self.assertIn("#define GEN_DEFERRED_SLOTS_OS2 240\n", cspace)
        self.assertIn("void gen_os2proc_wait_thread_reply(gen_token_t token, uint32_t st, uint32_t ended);", demux)
        # With os2_max_procs = 4: 4 × 15; with max_threads = 8: 16 × 7.
        codigo, err, cspace, _ = self.generar(("os2_max_procs = 16", "os2_max_procs = 4"))
        self.assertEqual((codigo, err), (0, ""))
        self.assertIn("#define GEN_DEFERRED_SLOTS_OS2 60\n", cspace)
        codigo, err, cspace, _ = self.generar(("max_threads = 16", "max_threads = 8"))
        self.assertEqual(codigo, 0, err)
        self.assertIn("#define GEN_DEFERRED_SLOTS_OS2 112\n", cspace)

    def test_valor_a_mano(self):
        codigo, err, _, _ = self.generar(("personality = true", "personality = true\ndeferred_slots = 240"))
        self.assertNotEqual(codigo, 0)
        self.assertIn("server[os2].deferred_slots: el banco de la personalidad lo calcula stubgen", err)

    def test_region_deferred(self):
        # With the time server, its check of ST keeps the bank inside DEFERRED: the check is called directly.
        sys.path.insert(0, str(RAIZ / "tools" / "stubgen"))
        import modelo

        class Srv:
            personality, nombre, deferred_slots = True, "os2", 0

        s = Srv()
        modelo._banco_personalidad([s], 64, 17, "idl/servers.toml")
        self.assertEqual(s.deferred_slots, 1024)
        with self.assertRaises(modelo.ErrorEsquema) as e:
            modelo._banco_personalidad([s], 65, 17, "idl/servers.toml")
        self.assertIn("1040, no cabe en la región DEFERRED de 1024 ranuras", str(e.exception))
