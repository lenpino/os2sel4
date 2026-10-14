"""Pruebas de R2: la IDL y el mapa iniciales cubren exactamente hello.exe."""

import sys
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(RAIZ / "tools" / "stubgen"))

import modelo  # noqa: E402


def importaciones_de_hello():
    texto = (RAIZ / "test" / "fixtures" / "hello.imports.txt").read_text()
    return {l.strip() for l in texto.splitlines() if l.strip() and not l.startswith("#")}


class Contenido(unittest.TestCase):
    def setUp(self):
        self.m = modelo.cargar(RAIZ / "idl", RAIZ / "api")

    def test_mapa_cubre_exactamente_hello_imports(self):
        mapa = {f"{d.nombre}.{e.ordinal}" for d in self.m.dlls for e in d.exports}
        esperado = importaciones_de_hello()
        self.assertEqual(len(esperado), 11)
        self.assertEqual(mapa, esperado)

    def test_clases_segun_d47(self):
        # Todas remotas salvo DosQueryDBCSEnv, que es local (D-46, D-47).
        clases = {f"{d.nombre}.{e.ordinal}": e.clase for d in self.m.dlls for e in d.exports}
        self.assertEqual(clases.pop("NLS.6"), "local")
        self.assertEqual(set(clases.values()), {"remote"})

    def test_servicios_iniciales(self):
        servicios = {
            s.nombre: (s.id, s.servidor, [op.nombre for op in s.operaciones]) for s in self.m.servicios
        }
        self.assertEqual(
            servicios,
            {
                "handle": (1, "os2", ["write", "close", "reset", "seek", "query_type"]),
                "sysinfo": (2, "os2", ["query_cp", "query_sysinfo"]),
                "process": (3, "os2", ["exit"]),
                "mem": (4, "memory", ["alloc", "free"]),
            },
        )


if __name__ == "__main__":
    unittest.main()
