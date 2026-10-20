"""Tests of the static portability rule (Spec SP, R1; D-145, D-183, D-184):
every pattern is detected in code and ignored in comments and literals, and
the exception list requires «path  # D-nnn» and findings. Runs
scripts/check_portability.py over files written in a temporary directory."""

import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
CHECKER = RAIZ / "scripts" / "check_portability.py"


class ReglaPortabilidad(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.excepciones = self.tmp / "exceptions.txt"
        self.excepciones.write_text("# header only\n")

    def tearDown(self):
        shutil.rmtree(self.tmp)

    def escribir(self, ruta, texto):
        p = self.tmp / ruta
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(texto)
        return ruta

    def correr(self, modo, *rutas):
        r = subprocess.run([sys.executable, "-I", str(CHECKER), modo, str(self.excepciones)],
                           input="\0".join(rutas), cwd=self.tmp, capture_output=True, text=True)
        return r.returncode, r.stdout

    def detecta(self, codigo, patron, nombre="lib/x/x.c"):
        ruta = self.escribir(nombre, codigo)
        rc, salida = self.correr("check", ruta)
        self.assertEqual(rc, 1, salida)
        self.assertIn(patron, salida)

    def ignora(self, codigo, nombre="lib/x/x.c"):
        ruta = self.escribir(nombre, codigo)
        rc, salida = self.correr("check", ruta)
        self.assertEqual(rc, 0, salida)

    # --- D-183: architecture macros ---------------------------------------

    def test_macros_de_arquitectura(self):
        casos = [
            ("#ifdef CONFIG_VTX\nint a;\n#endif\n", "CONFIG_VTX"),
            ("#ifndef CONFIG_VTX\nint a;\n#endif\n", "CONFIG_VTX"),
            ("#if defined(CONFIG_X86_64)\nint a;\n#endif\n", "CONFIG_X86_64"),
            ("#if CONFIG_ARCH_X86 && 1\nint a;\n#endif\n", "CONFIG_ARCH_X86"),
            ("#ifdef __x86_64__\nint a;\n#endif\n", "__x86_64__"),
            ("#if defined(__i386__)\nint a;\n#endif\n", "__i386__"),
            ("#ifdef __aarch64__\nint a;\n#endif\n", "__aarch64__"),
            ("int v = CONFIG_VTX;\n", "CONFIG_VTX"),
        ]
        for codigo, patron in casos:
            with self.subTest(patron=patron, codigo=codigo):
                self.detecta(codigo, patron)

    def test_macros_en_comentario_o_literal(self):
        self.ignora("/* #ifdef CONFIG_VTX */\n// __x86_64__ and CONFIG_ARCH_X86\n"
                    "const char *s = \"CONFIG_X86_64 __aarch64__ __i386__\";\n")

    def test_nombres_parecidos_no_cuentan(self):
        self.ignora("int CONFIG_VTXX_NOT;\nint MY_CONFIG_VTX;\nint config_vtx;\n")

    # --- D-183: inline assembly -------------------------------------------

    def test_ensamblador_en_linea(self):
        self.detecta("void f(void) { __asm__(\"nop\"); }\n", "__asm__")
        self.detecta("void f(void) { asm volatile(\"nop\"); }\n", "asm")
        self.detecta("#define BARRIER() asm(\"\" ::: \"memory\")\n", "asm", "lib/x/x.h")

    def test_ensamblador_en_comentario_o_literal(self):
        self.ignora("/* __asm__(\"nop\") */\n// see prog.asm\nconst char *s = \"asm\";\n")

    def test_asm_fuera_de_c_no_cuenta(self):
        # In Open Watcom assembly sources «asm» is not the C keyword.
        self.ignora("; see prog.asm\nasm db 0\n", "test/x/p.asm")

    # --- D-183: register context -------------------------------------------

    def test_contexto_de_registros(self):
        self.detecta("seL4_UserContext regs;\n", "seL4_UserContext")

    def test_contexto_en_comentario_o_literal(self):
        self.ignora("/* seL4_UserContext */\nconst char *s = \"seL4_UserContext\";\n")

    # --- D-183: assembly files ---------------------------------------------

    def test_archivos_de_ensamblador(self):
        self.detecta("    ret\n", "archivo S", "lib/x/entry.S")
        self.detecta("    ret\n", "archivo s", "lib/x/entry.s")

    def test_ensamblador_en_las_zonas(self):
        for ruta in ("lib/x/arch/x86_64/entry.S", "monitor/entry.s", "lib/x/arch/x86_64/a.c"):
            with self.subTest(ruta=ruta):
                self.ignora("#ifdef CONFIG_VTX\n__asm__(\"nop\");\n#endif\nseL4_UserContext r;\n", ruta)

    # --- D-145 (unchanged) ---------------------------------------------------

    def test_patrones_de_d145(self):
        self.detecta("#include <sel4/arch/mapping.h>\n", "<sel4/arch/mapping.h>")
        self.detecta("int x = seL4_X86_4K;\n", "seL4_X86_4K")
        self.detecta("int ept_pd;\n", "ept_pd")
        self.ignora("int ROOT_DEPTH;\n/* EPT */\nconst char *s = \"PDPT de la EPT\";\n")

    # --- Exception list (D-184) ----------------------------------------------

    def test_excepcion_con_decision(self):
        ruta = self.escribir("lib/x/x.c", "#ifdef CONFIG_VTX\n#endif\n")
        self.excepciones.write_text("# header\nlib/x/x.c  # D-183 (SP, R1)\n")
        rc, salida = self.correr("check", ruta)
        self.assertEqual(rc, 0, salida)
        self.assertIn("(1 excepciones)", salida)

    def test_excepcion_sin_decision(self):
        ruta = self.escribir("lib/x/x.c", "#ifdef CONFIG_VTX\n#endif\n")
        for linea in ("lib/x/x.c\n", "lib/x/x.c  # sin decisión\n", "lib/x/x.c  # D-\n"):
            with self.subTest(linea=linea):
                self.excepciones.write_text(linea)
                rc, salida = self.correr("check", ruta)
                self.assertEqual(rc, 1, salida)
                self.assertIn("sin decisión", salida)

    def test_excepcion_sin_apariciones(self):
        ruta = self.escribir("lib/x/x.c", "int a;\n")
        self.excepciones.write_text("lib/x/x.c  # D-146\n")
        rc, salida = self.correr("check", ruta)
        self.assertEqual(rc, 1, salida)
        self.assertIn("no tiene apariciones", salida)

    def test_excepcion_inexistente(self):
        ruta = self.escribir("lib/x/x.c", "int a;\n")
        self.excepciones.write_text("lib/x/y.c  # D-146\n")
        rc, salida = self.correr("check", ruta)
        self.assertEqual(rc, 1, salida)
        self.assertIn("no es un archivo versionado", salida)

    def test_lista_vacia(self):
        ruta = self.escribir("lib/x/x.c", "int a;\n")
        rc, salida = self.correr("check", ruta)
        self.assertEqual(rc, 0, salida)
        self.assertIn("(0 excepciones)", salida)

    def test_list_ignora_las_excepciones(self):
        ruta = self.escribir("lib/x/x.c", "#ifdef CONFIG_VTX\n#endif\n")
        self.excepciones.write_text("lib/x/x.c  # D-183\n")
        rc, salida = self.correr("list", ruta)
        self.assertEqual(rc, 0, salida)
        self.assertEqual(salida, "lib/x/x.c: CONFIG_VTX\n")


if __name__ == "__main__":
    unittest.main()
