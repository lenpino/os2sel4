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
                "task": (5, "root", ["ready", "create", "create_thread", "start_thread", "quiesce",
                                     "destroy", "fault_info", "stats"]),
                "console": (6, "console", ["write", "query"]),
            },
        )

    def test_console_s7(self):
        # Spec S7, R1 (D-62): write de hasta 440 bytes sin fragment y query
        # con flags; ambas responden; el id 3 queda sin declarar (D-64).
        (con,) = [s for s in self.m.servicios if s.nombre == "console"]
        ops = {op.nombre: op for op in con.operaciones}
        self.assertEqual({op.id for op in ops.values()}, {1, 2})
        self.assertTrue(all(op.reply for op in ops.values()))
        w = ops["write"]
        self.assertIsNone(w.suma)
        self.assertEqual([(c.nombre, c.tipo, c.max) for c in w.entradas], [("buf", "bytes", 440)])
        self.assertEqual([(c.nombre, c.tipo) for c in w.salidas], [("written", "u32")])
        q = ops["query"]
        self.assertEqual(q.entradas, [])
        self.assertEqual([(c.nombre, c.tipo) for c in q.salidas], [("flags", "u32")])

    def test_servidores_e1(self):
        # Ids, orden de arranque y recursos de la enmienda S3 (E1).
        srv = self.m.servidores
        self.assertEqual((srv.root.id, srv.root.clientes), (4, ["server"]))
        self.assertEqual((srv.max_tasks, srv.max_threads, srv.task_untyped_bits), (64, 16, 22))
        self.assertEqual([(s.nombre, s.id) for s in srv.servidores], [("memory", 2), ("console", 3), ("os2", 1)])
        self.assertEqual([s.nombre for s in srv.servidores if s.pool_percent], ["memory"])
        self.assertEqual({s.nombre: s.ioports for s in srv.servidores if s.ioports}, {"console": [(0x3F8, 0x3FF)]})
        self.assertEqual([s.nombre for s in srv.servidores if s.personality], ["os2"])
        self.assertEqual([s.nombre for s in srv.servidores if s.bootfs], ["os2"])

    def test_servidores_enmienda_s5(self):
        # Enmienda S5 (D-82, D-83): memoria con CNode de 2^18 y Untyped de
        # 2^24; los demás con los valores por omisión; ventana de 2^28.
        srv = self.m.servidores
        self.assertEqual(
            {s.nombre: (s.cnode_bits, s.untyped_bits) for s in srv.servidores},
            {"memory": (18, 24), "console": (12, 22), "os2": (12, 22)},
        )
        self.assertEqual(srv.load_window_bits, 28)


if __name__ == "__main__":
    unittest.main()
