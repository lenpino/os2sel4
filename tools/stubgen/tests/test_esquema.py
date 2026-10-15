"""Pruebas de R1 y de E2 (enmienda S3): stubgen rechaza cada entrada inválida con
`archivo:clave: motivo`."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

STUBGEN = Path(__file__).resolve().parents[1] / "stubgen.py"

IDL_SVC = """\
[service]
name = "svc"
id = 1
server = "os2"

[[op]]
name = "put"
id = 1
reply = true
in = [
  { name = "h",   type = "u32" },
  { name = "buf", type = "bytes", max = 64 },
]
out = [
  { name = "n", type = "u32" },
]

[[op]]
name = "get"
id = 2
reply = true
in = [
  { name = "h", type = "u32" },
]
"""

IDL_OTRO = """\
[service]
name = "otro"
id = 2
server = "memory"
"""

API_DLL = """\
[dll]
name = "TESTDLL"
id = 1

[[export]]
ordinal = 10
name = "TestPut"
kind = "remote"
op = "svc.put"
on_bad_pointer = "error"
source = "prueba"
params = [
  { name = "h",  type = "u32", to = "h" },
  { name = "p",  type = "ptr", dir = "in", size = "cb", to = "buf" },
  { name = "cb", type = "u32" },
  { name = "pn", type = "ptr", dir = "out", size = 4, from = "n" },
]

[[export]]
ordinal = 11
name = "TestGet"
kind = "remote"
op = "svc.get"
on_bad_pointer = "error"
source = "prueba"
params = [
  { name = "h", type = "u32", to = "h" },
]
"""

SERVERS = """\
[root]
id = 4
clients = ["server"]

[limits]
max_tasks = 64
max_threads = 16
task_untyped_bits = 22

[[server]]
name = "memory"
id = 2
elf = "memory"
boot_order = 1
priority = 200
clients = ["os2", "native", "server"]
untyped_pool_percent = 50

[[server]]
name = "console"
id = 3
elf = "console"
boot_order = 2
priority = 200
clients = ["os2", "native", "server"]
ioports = [[0x3F8, 0x3FF]]

[[server]]
name = "os2"
id = 1
elf = "os2"
boot_order = 3
priority = 190
clients = ["os2", "native", "server"]
personality = true
bootfs = true

[[boot_task]]
name = "s3test"
elf = "s3test"
priority = 100
"""

ERRORS = """\
[[error]]
name = "ERROR_INVALID_FUNCTION"
value = 1
source = "prueba"

[[error]]
name = "ERROR_INVALID_PARAMETER"
value = 87
source = "prueba"

[[error]]
name = "ERROR_INVALID_ADDRESS"
value = 487
source = "prueba"
"""


class Esquema(unittest.TestCase):
    """Cada prueba parte de entradas válidas y cambia una sola cosa."""

    def correr(self, cambios=None, extra=None, args=("--idl", "idl", "--api", "api")):
        """Escribe las entradas con `cambios` {archivo: (viejo, nuevo)} y ejecuta stubgen."""
        archivos = {
            "idl/servers.toml": SERVERS,
            "idl/svc.toml": IDL_SVC,
            "idl/otro.toml": IDL_OTRO,
            "api/dll.toml": API_DLL,
            "api/errors.toml": ERRORS,
        }
        for nombre, (viejo, nuevo) in (cambios or {}).items():
            self.assertIn(viejo, archivos[nombre], "el cambio no se aplica")
            archivos[nombre] = archivos[nombre].replace(viejo, nuevo, 1)
        archivos.update(extra or {})
        with tempfile.TemporaryDirectory() as tmp:
            for nombre, texto in archivos.items():
                ruta = Path(tmp, nombre)
                ruta.parent.mkdir(parents=True, exist_ok=True)
                ruta.write_text(texto)
            r = subprocess.run(
                [sys.executable, str(STUBGEN), *args],
                cwd=tmp,
                capture_output=True,
                text=True,
            )
        return r.returncode, r.stderr.strip()

    def rechaza(self, mensaje, cambios=None, extra=None):
        codigo, err = self.correr(cambios, extra)
        self.assertNotEqual(codigo, 0)
        self.assertEqual(err, mensaje)

    def test_entradas_validas(self):
        self.assertEqual(self.correr(), (0, ""))

    def test_id_de_servicio_duplicado(self):
        self.rechaza(
            "idl/svc.toml:service.id: id 2 duplicado (ya en idl/otro.toml)",
            {"idl/svc.toml": ("id = 1\nserver", "id = 2\nserver")},
        )

    def test_id_de_operacion_duplicado(self):
        self.rechaza(
            "idl/svc.toml:op[get].id: id 1 duplicado",
            {"idl/svc.toml": ('name = "get"\nid = 2', 'name = "get"\nid = 1')},
        )

    def test_id_de_dll_duplicado(self):
        self.rechaza(
            "api/otra.toml:dll.id: id 1 duplicado (ya en api/dll.toml)",
            extra={"api/otra.toml": '[dll]\nname = "OTRA"\nid = 1\n'},
        )

    def test_nombre_de_servicio_duplicado(self):
        self.rechaza(
            "idl/svc.toml:service.name: nombre «otro» duplicado (ya en idl/otro.toml)",
            {"idl/svc.toml": ('name = "svc"', 'name = "otro"')},
        )

    def test_nombre_de_operacion_duplicado(self):
        self.rechaza(
            "idl/svc.toml:op[put].name: nombre «put» duplicado",
            {"idl/svc.toml": ('name = "get"', 'name = "put"')},
        )

    def test_nombre_de_export_duplicado(self):
        self.rechaza(
            "api/dll.toml:export[11].name: nombre «TestPut» duplicado",
            {"api/dll.toml": ('name = "TestGet"', 'name = "TestPut"')},
        )

    def test_ordinal_duplicado(self):
        self.rechaza(
            "api/dll.toml:export[10].ordinal: ordinal 10 duplicado",
            {"api/dll.toml": ("ordinal = 11", "ordinal = 10")},
        )

    def test_op_inexistente(self):
        self.rechaza(
            "api/dll.toml:export[11].op: op «svc.nada» no existe",
            {"api/dll.toml": ('op = "svc.get"', 'op = "svc.nada"')},
        )

    def test_to_inexistente(self):
        self.rechaza(
            "api/dll.toml:export[10].params[p].to: «nada» no existe en svc.put.in",
            {"api/dll.toml": ('to = "buf"', 'to = "nada"')},
        )

    def test_to_de_otro_tipo(self):
        self.rechaza(
            "api/dll.toml:export[10].params[h].to: «buf» es bytes y el parámetro requiere u32",
            {"api/dll.toml": ('to = "h" },\n  { name = "p"', 'to = "buf" },\n  { name = "p"')},
        )

    def test_from_inexistente(self):
        self.rechaza(
            "api/dll.toml:export[10].params[pn].from: «nada» no existe en svc.put.out",
            {"api/dll.toml": ('from = "n"', 'from = "nada"')},
        )

    def test_from_de_otro_tipo(self):
        # Un ptr de salida de tamaño variable se enlaza con bytes, no con u32.
        self.rechaza(
            "api/dll.toml:export[10].params[pn].from: «n» es u32 y el parámetro requiere bytes",
            {"api/dll.toml": ('size = 4, from = "n"', 'size = "cb", from = "n"')},
        )

    def test_ptr_sin_dir(self):
        self.rechaza(
            "api/dll.toml:export[10].params[p].dir: ptr sin dir",
            {"api/dll.toml": ('dir = "in", ', "")},
        )

    def test_ptr_sin_size(self):
        self.rechaza(
            "api/dll.toml:export[10].params[pn].size: ptr sin size",
            {"api/dll.toml": ("size = 4, ", "")},
        )

    def test_size_que_no_es_u32(self):
        self.rechaza(
            "api/dll.toml:export[10].params[p].size: «cb» es i32, no u32",
            {"api/dll.toml": ('{ name = "cb", type = "u32" }', '{ name = "cb", type = "i32" }')},
        )

    def test_bytes_sin_max(self):
        self.rechaza(
            "idl/svc.toml:op[put].in[buf].max: bytes sin max",
            {"idl/svc.toml": (', max = 64 }', " }")},
        )

    def test_export_sin_source(self):
        self.rechaza(
            "api/dll.toml:export[11].source: entrada sin source",
            {"api/dll.toml": ('on_bad_pointer = "error"\nsource = "prueba"\nparams = [\n  { name = "h", type',
                              'on_bad_pointer = "error"\nparams = [\n  { name = "h", type')},
        )

    def test_error_sin_source(self):
        self.rechaza(
            "api/errors.toml:error[ERROR_INVALID_PARAMETER].source: entrada sin source",
            {"api/errors.toml": ('value = 87\nsource = "prueba"', "value = 87")},
        )

    def test_error_usado_ausente(self):
        self.rechaza(
            "api/errors.toml:error: falta «ERROR_INVALID_ADDRESS», que usa el código generado",
            {"api/errors.toml": ('[[error]]\nname = "ERROR_INVALID_ADDRESS"\nvalue = 487\nsource = "prueba"\n', "")},
        )


class EsquemaServidores(unittest.TestCase):
    """Casos de E2 (enmienda S3 de S2): servers.toml y service.server."""

    correr = Esquema.correr
    rechaza = Esquema.rechaza

    def test_id_de_servidor_duplicado(self):
        self.rechaza(
            "idl/servers.toml:server[console].id: id 2 duplicado (ya en server[memory])",
            {"idl/servers.toml": ('name = "console"\nid = 3', 'name = "console"\nid = 2')},
        )

    def test_nombre_de_servidor_duplicado(self):
        self.rechaza(
            "idl/servers.toml:server[memory].name: nombre «memory» duplicado",
            {"idl/servers.toml": ('name = "console"', 'name = "memory"')},
        )

    def test_id_fuera_de_rango(self):
        self.rechaza(
            "idl/servers.toml:server[console].id: 16 fuera del rango 1..15",
            {"idl/servers.toml": ('name = "console"\nid = 3', 'name = "console"\nid = 16')},
        )

    def test_id_igual_a_root(self):
        self.rechaza(
            "idl/servers.toml:server[console].id: id 4 es el de root",
            {"idl/servers.toml": ('name = "console"\nid = 3', 'name = "console"\nid = 4')},
        )

    def test_boot_order_duplicado(self):
        self.rechaza(
            "idl/servers.toml:server[console].boot_order: boot_order 1 duplicado (ya en server[memory])",
            {"idl/servers.toml": ("boot_order = 2", "boot_order = 1")},
        )

    def test_boot_order_con_huecos(self):
        self.rechaza(
            "idl/servers.toml:server.boot_order: falta boot_order 3 (sin huecos desde 1)",
            {"idl/servers.toml": ("boot_order = 3", "boot_order = 4")},
        )

    def test_cliente_desconocido(self):
        self.rechaza(
            "idl/servers.toml:server[memory].clients: «otro» no es uno de os2, native, server",
            {"idl/servers.toml": ('clients = ["os2", "native", "server"]', 'clients = ["os2", "otro"]')},
        )

    def test_pool_fuera_de_rango(self):
        self.rechaza(
            "idl/servers.toml:server[memory].untyped_pool_percent: 91 fuera del rango 1..90",
            {"idl/servers.toml": ("untyped_pool_percent = 50", "untyped_pool_percent = 91")},
        )

    def test_pool_en_dos_servidores(self):
        self.rechaza(
            "idl/servers.toml:server[console].untyped_pool_percent: untyped_pool_percent ya está en server[memory]",
            {"idl/servers.toml": ("ioports = [[0x3F8, 0x3FF]]", "ioports = [[0x3F8, 0x3FF]]\nuntyped_pool_percent = 10")},
        )

    def test_personality_en_dos_servidores(self):
        self.rechaza(
            "idl/servers.toml:server[os2].personality: personality ya está en server[console]",
            {"idl/servers.toml": ("ioports = [[0x3F8, 0x3FF]]", "ioports = [[0x3F8, 0x3FF]]\npersonality = true")},
        )

    def test_service_server_desconocido(self):
        self.rechaza(
            "idl/otro.toml:service.server: «disco» no es uno de os2, memory, console, root",
            {"idl/otro.toml": ('server = "memory"', 'server = "disco"')},
        )

    def test_service_server_root_valido(self):
        self.assertEqual(self.correr({"idl/otro.toml": ('server = "memory"', 'server = "root"')}), (0, ""))

    def test_max_tasks_fuera_de_rango(self):
        self.rechaza(
            "idl/servers.toml:limits.max_tasks: 257 fuera del rango 2..256",
            {"idl/servers.toml": ("max_tasks = 64", "max_tasks = 257")},
        )

    def test_max_threads_fuera_de_rango(self):
        self.rechaza(
            "idl/servers.toml:limits.max_threads: 17 fuera del rango 2..16",
            {"idl/servers.toml": ("max_threads = 16", "max_threads = 17")},
        )

    def test_task_untyped_bits_fuera_de_rango(self):
        self.rechaza(
            "idl/servers.toml:limits.task_untyped_bits: 15 fuera del rango 16..28",
            {"idl/servers.toml": ("task_untyped_bits = 22", "task_untyped_bits = 15")},
        )

    # Enmienda S5 (D-82, D-83): cnode_bits, untyped_bits y load_window_bits.

    def test_cnode_bits_fuera_de_rango(self):
        self.rechaza(
            "idl/servers.toml:server[memory].cnode_bits: 11 fuera del rango 12..20",
            {"idl/servers.toml": ("untyped_pool_percent = 50", "untyped_pool_percent = 50\ncnode_bits = 11")},
        )

    def test_untyped_bits_fuera_de_rango(self):
        self.rechaza(
            "idl/servers.toml:server[memory].untyped_bits: 29 fuera del rango 16..28",
            {"idl/servers.toml": ("untyped_pool_percent = 50", "untyped_pool_percent = 50\nuntyped_bits = 29")},
        )

    def test_cnode_que_no_cabe_en_el_untyped(self):
        # 2^18 ranuras de 32 bytes son 8 MB: no caben en el Untyped por omisión (4 MB).
        self.rechaza(
            "idl/servers.toml:server[memory].cnode_bits: un CNode de 2^18 ranuras no cabe en un Untyped de 2^22 bytes",
            {"idl/servers.toml": ("untyped_pool_percent = 50", "untyped_pool_percent = 50\ncnode_bits = 18")},
        )

    def test_cnode_y_untyped_de_memoria_validos(self):
        cambio = ("untyped_pool_percent = 50", "untyped_pool_percent = 50\ncnode_bits = 18\nuntyped_bits = 24")
        self.assertEqual(self.correr({"idl/servers.toml": cambio}), (0, ""))

    def test_load_window_bits_fuera_de_rango(self):
        self.rechaza(
            "idl/servers.toml:limits.load_window_bits: 31 fuera del rango 16..30",
            {"idl/servers.toml": ("task_untyped_bits = 22", "task_untyped_bits = 22\nload_window_bits = 31")},
        )

    def test_servers_por_argumento(self):
        # --servers apunta a otro archivo; el de idl/ no se usa.
        args = ("--idl", "idl", "--api", "api", "--servers", "otro/servers.toml")
        self.assertEqual(
            self.correr(cambios={"idl/servers.toml": ("max_tasks = 64", "max_tasks = 999")},
                        extra={"otro/servers.toml": SERVERS}, args=args),
            (0, ""),
        )

    def test_varias_idl_se_combinan(self):
        args = ("--idl", "idl", "--idl", "idl2", "--api", "api")
        extra = {"idl2/eco.toml": '[service]\nname = "eco"\nid = 250\nserver = "memory"\n'}
        self.assertEqual(self.correr(extra=extra, args=args), (0, ""))
        # Un id repetido entre carpetas se detecta igual que dentro de una.
        extra = {"idl2/eco.toml": '[service]\nname = "eco"\nid = 2\nserver = "memory"\n'}
        codigo, err = self.correr(extra=extra, args=args)
        self.assertEqual((codigo, err), (1, "idl2/eco.toml:service.id: id 2 duplicado (ya en idl/otro.toml)"))


if __name__ == "__main__":
    unittest.main()
