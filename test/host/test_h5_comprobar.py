"""Host tests of scripts/h5_comprobar.py (Spec H5, «H5b: aceptación»,
criteria 2 and 4), with synthetic logs in the format of servers/os2/os2.c and
mutations of them."""

import subprocess
import sys
import tempfile
import tomllib
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(RAIZ / "scripts"))

import h5_comprobar as h  # noqa: E402

SERVIDORES = [f"S3 servidor {s} listo" for s in h.SERVIDORES]
SEM = "os2: sem esperas=0 alarma=0 banco=0"
TABLAS = "0/1/1,0/2/2,0/5/5,4/4/8,11/7/18"


def estadisticas(libres=96221, usados=0, espacios=0, tablas=TABLAS, objetos="0,0", consola=0,
                 tareas="492783616,0", piso="0x1ff80000"):
    return (f"os2: estadisticas vmctl={libres},{usados},{espacios} tablas={tablas} objetos={objetos} "
            f"consola={consola} tareas={tareas} piso={piso}")


def corrida(pid, est=None, sem=SEM, fin="motivo=exit codigo=0"):
    return [f"os2: exec HITO5.EXE pid={pid} hmod={2 * pid}",
            f"os2: terminacion pid={pid} modulo=HITO5 hmod={2 * pid + 1}",
            f"os2: terminacion pid={pid} rutinas=1",
            f"os2: fin pid={pid} {fin}", sem, est or estadisticas()]


def serial(*corridas, final=True):
    lineas = ["S1 OK B seL4=16.0.0 untypeds=93", "memoria: presupuestos pool=1 objetos=1"] + SERVIDORES
    for c in corridas:
        lineas += c
    return lineas + (["os2: arranque terminado"] if final else [])


COM1 = ["hito5: hilos=4 registros=4000 bytes=210361 dll=ok", h.TERMINACION] * 3


class Comprobar(unittest.TestCase):
    def ok(self, com2, com1=COM1, n=3):
        r, datos = h.comprobar(com2, com1, n)
        self.assertEqual(r, 0)
        return datos

    def falla(self, com2, texto, com1=COM1, n=3):
        with self.assertRaises(h.Falla) as e:
            h.comprobar(com2, com1, n)
        self.assertIn(texto, str(e.exception))

    def incompleto(self, com2, com1=COM1, n=3):
        self.assertEqual(h.comprobar(com2, com1, n), (1, None))

    def test_tres_corridas_iguales(self):
        pids, est, _ = self.ok(serial(corrida(1), corrida(2), corrida(3)))
        self.assertEqual(pids, ["1", "2", "3"])
        self.assertEqual(est["activas"], "0/0/0/4/11")

    def test_libres_retenidas_y_piso_no_se_comparan(self):
        # The free frames move with the retained tables and piso only goes down.
        otra = estadisticas(libres=96000, tablas="0/1/1,0/2/2,0/5/5,4/6/10,11/9/20", piso="0x1ff70000")
        _, _, infos = self.ok(serial(corrida(1), corrida(2), corrida(3, est=otra)))
        self.assertEqual(infos[2]["piso"], "0x1ff70000")

    def test_crecen_los_frames_en_uso(self):
        self.falla(serial(corrida(1), corrida(2), corrida(3, est=estadisticas(usados=4))), "usados 0 -> 4")

    def test_difiere_la_segunda(self):
        self.falla(serial(corrida(1), corrida(2, est=estadisticas(espacios=1)), corrida(3)), "corrida 2")

    def test_tablas_activas(self):
        otra = estadisticas(tablas="0/1/1,0/2/2,0/5/5,5/3/8,11/7/18")
        self.falla(serial(corrida(1), corrida(2), corrida(3, est=otra)), "activas")

    def test_objetos(self):
        self.falla(serial(corrida(1), corrida(2), corrida(3, est=estadisticas(objetos="1,0"))), "objetos")

    def test_procesos_de_objetos(self):
        self.falla(serial(corrida(1), corrida(2), corrida(3, est=estadisticas(objetos="0,1"))), "procesos_objetos")

    def test_consola(self):
        self.falla(serial(corrida(1), corrida(2), corrida(3, est=estadisticas(consola=1))), "consola")

    def test_tareas(self):
        self.falla(serial(corrida(1), corrida(2), corrida(3, est=estadisticas(tareas="492783616,1"))), "tareas")

    def test_bytes_de_tareas(self):
        otra = estadisticas(tareas="492779520,0")
        self.falla(serial(corrida(1), corrida(2), corrida(3, est=otra)), "tareas_libres")

    def test_esperas_distintas_de_cero(self):
        for sem in ("os2: sem esperas=1 alarma=0 banco=0", "os2: sem esperas=0 alarma=7 banco=0",
                    "os2: sem esperas=0 alarma=0 banco=2"):
            with self.subTest(sem=sem):
                self.falla(serial(corrida(1), corrida(2, sem=sem), corrida(3)), "distintos de 0")

    def test_esperas_iguales_pero_no_cero(self):
        sem = "os2: sem esperas=1 alarma=0 banco=0"
        self.falla(serial(corrida(1, sem=sem), corrida(2, sem=sem), corrida(3, sem=sem)), "distintos de 0")

    def test_falta_la_linea_sem(self):
        c = corrida(2)
        c.remove(SEM)
        self.falla(serial(corrida(1), c, corrida(3)), "faltan")

    def test_falta_la_linea_de_estadisticas(self):
        self.falla(serial(corrida(1), corrida(2)[:-1], corrida(3)), "faltan")

    def test_estadisticas_mal_formadas(self):
        self.falla(serial(corrida(1), corrida(2), corrida(3, est="os2: estadisticas vmctl=1,2")), "mal formada")

    def test_codigo_distinto_de_cero(self):
        self.falla(serial(corrida(1), corrida(2, fin="motivo=exit codigo=12"), corrida(3)), "código 0")

    def test_excepcion(self):
        fin = "motivo=excepcion tipo=1 numero=0xc0000005 eip=0 modulo=HITO5 offset=0"
        self.falla(serial(corrida(1), corrida(2, fin=fin), corrida(3)), "código 0")

    def test_lineas_de_falla(self):
        for linea in ("files: error interno", "objetos: tabla", "os2: hilo falla x", "S3 FALLO SERVIDOR os2",
                      "monitor: error de seL4 3", "os2: terminación incompleta X", "os2: carga X",
                      "os2: estado no declarado etiqueta=1",
                      "<<seL4(CPU 0) [x] Attempted reply operation when no reply cap>>"):
            with self.subTest(linea=linea):
                c = corrida(2)
                c.insert(1, linea)
                self.falla(serial(corrida(1), c, corrida(3)), linea.split(" [")[0][:12])

    def test_presupuestos_no_es_falla(self):
        self.ok(serial(corrida(1), corrida(2), corrida(3)))

    def test_esperas_liberadas_es_normal(self):
        c = corrida(2)
        c.insert(4, "os2: esperas liberadas pid=2 hilo=3 fichas=0 banco=0")
        self.ok(serial(corrida(1), c, corrida(3)))

    def test_sobra_una_corrida(self):
        self.falla(serial(corrida(1), corrida(2), corrida(3), corrida(4)), "más de los 3")

    def test_falta_una_corrida_al_terminar(self):
        self.falla(serial(corrida(1), corrida(2)), "2 programas de 3")

    def test_pid_repetido(self):
        self.falla(serial(corrida(1), corrida(2), corrida(2)), "PID repetidos")

    def test_incompleto_sin_arranque_terminado(self):
        self.incompleto(serial(corrida(1), corrida(2), corrida(3), final=False))

    def test_incompleto_a_mitad(self):
        self.incompleto(serial(corrida(1), final=False))

    def test_incompleto_sin_servidor(self):
        lineas = serial(corrida(1), corrida(2), corrida(3))
        lineas.remove("S3 servidor files listo")
        self.incompleto(lineas)

    def test_incompleto_sin_com1(self):
        self.incompleto(serial(corrida(1), corrida(2), corrida(3)), com1=COM1[:5])

    def test_ultima_corrida_sin_estadisticas_todavia(self):
        # The end of the last run is there but its lines are not yet: incomplete, not a failure.
        self.incompleto(serial(corrida(1), corrida(2), corrida(3)[:-2], final=False))


class Imagen(unittest.TestCase):
    def test_corridas_de_startup(self):
        self.assertEqual(h.corridas(), 3)

    def test_sin_limites_propios(self):
        # D-245, 8: the limits of the image come from idl/servers.toml.
        self.assertNotIn("limits", tomllib.loads(h.IMAGEN.read_text()))

    def test_servidores_de_s12(self):
        nombres = [s["name"] for s in tomllib.loads(h.IMAGEN.read_text())["server"]]
        self.assertEqual(sorted(nombres), sorted(h.SERVIDORES))


class Linea(unittest.TestCase):
    def test_codigos_de_salida(self):
        with tempfile.TemporaryDirectory() as tmp:
            com2, com1 = Path(tmp) / "com2", Path(tmp) / "com1"
            com1.write_text("\r\n".join(COM1) + "\r\n")
            casos = ((serial(corrida(1), corrida(2), corrida(3)), 0),
                     (serial(corrida(1), final=False), 1),
                     (serial(corrida(1), corrida(2), corrida(3, est=estadisticas(usados=4))), 2))
            for lineas, rc in casos:
                com2.write_text("\r\n".join(lineas) + "\r\n")
                r = subprocess.run([sys.executable, str(RAIZ / "scripts" / "h5_comprobar.py"), str(com2), str(com1)],
                                   capture_output=True, text=True, check=False)
                self.assertEqual(r.returncode, rc, r.stdout)


if __name__ == "__main__":
    unittest.main()
