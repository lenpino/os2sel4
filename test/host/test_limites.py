"""Single source of the limits (D-245, 8): every test image of scripts/build.sh
builds with the [limits] of idl/servers.toml. The stubgen commands are taken
from build.sh itself and loaded with the stubgen model, the same input the
generated constants come from; a test image that writes its own [limits] with
another value makes the test fail."""

import re
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(RAIZ / "tools" / "stubgen"))

import modelo  # noqa: E402

BUILD = RAIZ / "scripts" / "build.sh"
CI = RAIZ / "scripts" / "ci.sh"


def comandos_de_build():
    """{image: [arguments of stubgen.py]} for every image branch of build.sh."""
    texto = BUILD.read_text().replace("\\\n", " ")
    comandos, imagenes = {}, []
    for linea in texto.splitlines():
        if re.match(r"\s*(if|elif) \[ \"\$IMAGE\" = ", linea):
            imagenes = re.findall(r"\"\$IMAGE\" = (\w+)", linea)
        elif re.match(r"\s*fi\b", linea):
            imagenes = []
        elif imagenes and "tools/stubgen/stubgen.py" in linea:
            args = linea.split("stubgen.py", 1)[1].split()
            for imagen in imagenes:
                comandos[imagen] = [a.strip('"').replace("$ROOT", str(RAIZ)).replace("$IMAGE", imagen)
                                    for a in args]
    return comandos


def opciones(args, nombre):
    return [args[i + 1] for i, a in enumerate(args) if a == nombre]


def limites(args, servidores=None):
    """The [limits] values the image builds with: {key: value}."""
    m = modelo.cargar(opciones(args, "--idl"), opciones(args, "--api"),
                      servidores or (opciones(args, "--servers") or [None])[0])
    return {k: getattr(m.servidores, k) for k in modelo.LIMITES}


def diferencias(valores, produccion):
    return {k: (v, produccion[k]) for k, v in valores.items() if v != produccion[k]}


class FuenteUnica(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.comandos = comandos_de_build()
        srv = modelo._cargar_servidores(RAIZ / "idl" / "servers.toml")
        cls.produccion = {k: getattr(srv, k) for k in modelo.LIMITES}

    def test_build_tiene_todas_las_imagenes_de_ci(self):
        texto = CI.read_text()
        variantes = set()
        for lista in re.findall(r"^VARIANTS_[AB]=\(([^)]*)\)", texto, re.M):
            variantes.update(lista.split())
        variantes.discard("s1")  # s1 is the production image: idl/servers.toml itself
        self.assertTrue(variantes)
        self.assertEqual(variantes - set(self.comandos), set())

    def test_cada_imagen_compila_con_los_limites_de_idl(self):
        for imagen, args in sorted(self.comandos.items()):
            with self.subTest(imagen=imagen):
                self.assertEqual(diferencias(limites(args), self.produccion), {})

    def test_ninguna_imagen_escribe_limits(self):
        for imagen, args in sorted(self.comandos.items()):
            with self.subTest(imagen=imagen):
                ruta = Path(opciones(args, "--servers")[0])
                self.assertNotIn("limits", modelo._leer_toml(ruta, str(ruta)))

    def test_control_negativo(self):
        # An image with its own window_bits is detected by the same check.
        args = self.comandos["s11"]
        original = Path(opciones(args, "--servers")[0])
        with tempfile.TemporaryDirectory() as tmp:
            copia = Path(tmp, "servers.toml")
            shutil.copy(original, copia)
            lim = "\n".join(f"{k} = {v}" for k, v in self.produccion.items() if k != "window_bits")
            copia.write_text(copia.read_text() + f"\n[limits]\n{lim}\nwindow_bits = 12\n")
            self.assertEqual(diferencias(limites(args, copia), self.produccion),
                             {"window_bits": (12, self.produccion["window_bits"])})


if __name__ == "__main__":
    unittest.main()
