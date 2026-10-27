"""Tests of the kal42 naming rule (Spec SK, R4; D-214): a clean tree passes,
and an identifier with the project prefix, the prefix in a file name and a
core/ implementation without kal42_ipc_ are each detected. Runs
scripts/check_kal42.py over trees written in a temporary directory; the
implementations are checked on the code stubgen generates from the example IDL
of test/host/ejemplo/."""

import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
CHECKER = RAIZ / "scripts" / "check_kal42.py"
STUBGEN = RAIZ / "tools" / "stubgen" / "stubgen.py"
EJEMPLO = RAIZ / "test" / "host" / "ejemplo"

# The prefix is split so that this file does not contain it.
OLD = "os2" + "sel4"


class Nombres(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.excepciones = self.tmp / "exceptions.txt"
        self.excepciones.write_text(f"# header\n{OLD.upper()}_CONFIG  # build\n{OLD}_lx  # personalidad\n")
        self.rutas = []
        # The clean tree: the exceptions are used, the layer has kal42_ names.
        self.escribir("CMakeLists.txt", f'set({OLD.upper()}_CONFIG "A")\ntarget_link_libraries(os2 {OLD}_lx)\n')
        self.escribir("lib/boot/kal42_boot.h", "#define KAL42_BOOT_PAGE 0x1000\nvoid kal42_puts(const char *s);\n")
        self.escribir("lib/clock/clock.c", "/* clock_now, os_status and gen_caller are not checked */\n")

    def tearDown(self):
        shutil.rmtree(self.tmp)

    def escribir(self, ruta, texto):
        p = self.tmp / ruta
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(texto)
        self.rutas.append(ruta)

    def correr(self):
        r = subprocess.run([sys.executable, "-I", str(CHECKER), "names", str(self.excepciones)],
                           input="\0".join(self.rutas), cwd=self.tmp, capture_output=True, text=True)
        return r.returncode, r.stdout

    def detecta(self, patron):
        rc, salida = self.correr()
        self.assertEqual(rc, 1, salida)
        self.assertIn(patron, salida)

    def test_arbol_limpio(self):
        rc, salida = self.correr()
        self.assertEqual(rc, 0, salida)
        self.assertIn("2 excepciones", salida)

    def test_identificador(self):
        self.escribir("servers/time/time.c", f"void f(void) {{ {OLD}_puts(\"x\"); }}\n")
        self.detecta(f"servers/time/time.c usa {OLD}_puts")

    def test_identificador_en_comentario_y_readme(self):
        self.escribir("lib/uart/uart.h", f"/* see {OLD.upper()}_BOOT_PAGE */\n")
        self.escribir("lib/uart/README.md", f"Uses `{OLD}_halt`.\n")
        self.detecta(f"lib/uart/uart.h usa {OLD.upper()}_BOOT_PAGE")
        self.detecta(f"lib/uart/README.md usa {OLD}_halt")

    def test_nombre_nuevo_parecido_a_una_excepcion(self):
        # The exceptions are names, not patterns.
        self.escribir("lib/CMakeLists.txt", f"set({OLD.upper()}_CONFIG_X 1)\nadd_library({OLD}_lx2 STATIC lx.c)\n")
        self.detecta(f"{OLD.upper()}_CONFIG_X {OLD}_lx2")

    def test_prefijo_dentro_de_otra_palabra(self):
        self.escribir("scripts/x.sh", f"cc -D{OLD.upper()}_NEW=1 lib{OLD}_boot.a\n")
        self.detecta(f"{OLD.upper()}_NEW {OLD}_boot")

    def test_nombre_de_archivo(self):
        self.escribir(f"lib/boot/{OLD}_boot.h", "#pragma once\n")
        self.detecta(f"lib/boot/{OLD}_boot.h: nombre de archivo")

    def test_fuera_del_alcance(self):
        self.escribir("docs/specs/X.md", f"`{OLD}_puts`\n")
        self.escribir(f"out/gen/{OLD}_x.h", f"{OLD}_puts\n")
        self.escribir("kernel/x.c", f"{OLD}_puts\n")
        rc, salida = self.correr()
        self.assertEqual(rc, 0, salida)

    def test_excepcion_sin_apariciones(self):
        self.excepciones.write_text(f"{OLD.upper()}_CONFIG  # build\n{OLD}_lx  # personalidad\n"
                                    f"{OLD.upper()}_GONE  # build\n")
        self.detecta(f"la excepción {OLD.upper()}_GONE no aparece")

    def test_excepcion_mal_formada(self):
        for linea in (f"{OLD.upper()}_*  # build", f"{OLD.upper()}_CONFIG", f"{OLD.upper()}_CONFIG  # capa",
                      "kal42_puts  # build"):
            with self.subTest(linea=linea):
                self.excepciones.write_text(f"{OLD.upper()}_CONFIG  # build\n{OLD}_lx  # personalidad\n{linea}\n")
                self.detecta("mal formada")


class Implementaciones(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.mkdtemp()

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp)

    def setUp(self):
        self.gen = Path(self.tmp, self.id().rsplit(".", 1)[1])
        subprocess.run([sys.executable, str(STUBGEN), "--idl", str(EJEMPLO / "idl"), "--api", str(EJEMPLO / "api"),
                        "--out", str(self.gen)], check=True, capture_output=True)

    def correr(self):
        r = subprocess.run([sys.executable, "-I", str(CHECKER), "impl", str(self.gen), str(EJEMPLO / "api"),
                            str(EJEMPLO / "idl")], capture_output=True, text=True)
        return r.returncode, r.stdout + r.stderr

    def cambiar(self, ruta, viejo, nuevo):
        p = self.gen / ruta
        texto = p.read_text()
        self.assertIn(viejo, texto)
        p.write_text(texto.replace(viejo, nuevo))

    def test_generado_limpio(self):
        rc, salida = self.correr()
        self.assertEqual(rc, 0, salida)

    def test_core_sin_prefijo_en_la_declaracion(self):
        self.cambiar("servers/proc/gen_turno_demux.h", "kal42_ipc_turno_tomar(", "turno_tomar(")
        rc, salida = self.correr()
        self.assertEqual(rc, 1, salida)
        self.assertIn("gen_turno_demux.h (core/) implementa turno_tomar", salida)

    def test_core_sin_prefijo_en_el_demultiplexor(self):
        self.cambiar("servers/proc/gen_turno_demux.c", "kal42_ipc_turno_tomar(caller, ", "turno_tomar(caller, ")
        rc, salida = self.correr()
        self.assertEqual(rc, 1, salida)
        self.assertIn("gen_turno_demux.c (core/) implementa turno_tomar", salida)

    def test_os2_con_prefijo(self):
        self.cambiar("servers/pers/gen_os2proc_demux.h", "os2proc_exit(", "kal42_ipc_os2proc_exit(")
        rc, salida = self.correr()
        self.assertEqual(rc, 1, salida)
        self.assertIn("gen_os2proc_demux.h (os2/) implementa kal42_ipc_os2proc_exit", salida)


if __name__ == "__main__":
    unittest.main()
