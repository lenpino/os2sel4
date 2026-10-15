"""Pruebas de R1 (S2), de E2 (enmienda S3) y de R1 (enmienda S8): stubgen
rechaza cada entrada inválida con `archivo:clave: motivo`."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

STUBGEN = Path(__file__).resolve().parents[1] / "stubgen.py"

STATUS = """\
[[status]]
name = "OK"
value = 0
description = "sin error"

[[status]]
name = "NO_MEMORY"
value = 1
description = "sin memoria"

[[status]]
name = "INVALID_ARGUMENT"
value = 2
description = "argumento inválido"

[[status]]
name = "QUOTA_EXCEEDED"
value = 7
description = "límite agotado"

[[status]]
name = "NOT_SUPPORTED"
value = 10
description = "no admitida"

[[status]]
name = "INTERNAL"
value = 11
description = "error interno"

[[status]]
name = "INVALID_HANDLE"
value = 12
description = "handle inválido"
"""

IDL_SVC = """\
[service]
name = "svc"
id = 3
server = "personality"

[[op]]
name = "put"
id = 1
reply = true
errors = ["ERROR_INVALID_PARAMETER"]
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
errors = []
in = [
  { name = "h", type = "u32" },
]
"""

IDL_OTRO = """\
[service]
name = "otro"
id = 2
server = "memory"

[[op]]
name = "nada"
id = 1
reply = true
errors = []
"""

IDL_IO = """\
[service]
name = "io"
id = 9
protocol = true

[[op]]
name = "write"
id = 1
reply = true
route = "h"
errors = ["INVALID_HANDLE"]
in = [
  { name = "h",   type = "handle" },
  { name = "buf", type = "bytes", max = 64 },
]
out = [
  { name = "n", type = "size" },
]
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

[[export]]
ordinal = 12
name = "TestIo"
kind = "remote"
op = "io.write"
on_bad_pointer = "error"
source = "prueba"
params = [
  { name = "h",  type = "u32", to = "h" },
  { name = "p",  type = "ptr", dir = "in", size = "cb", to = "buf" },
  { name = "cb", type = "u32" },
  { name = "pn", type = "ptr", dir = "out", size = 4, from = "n", range_error = "ERROR_INVALID_PARAMETER" },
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
clients = ["native", "server"]
ioports = [[0x3F8, 0x3FF]]
implements = ["io"]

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
name = "ERROR_INVALID_HANDLE"
value = 6
source = "prueba"

[[error]]
name = "ERROR_INVALID_PARAMETER"
value = 87
source = "prueba"

[[error]]
name = "ERROR_INVALID_ADDRESS"
value = 487
source = "prueba"

[[status_map]]
status = "INVALID_ARGUMENT"
apiret = "ERROR_INVALID_PARAMETER"
source = "prueba"

[[status_map]]
status = "NOT_SUPPORTED"
apiret = "ERROR_INVALID_FUNCTION"
source = "prueba"

[[status_map]]
status = "INVALID_HANDLE"
apiret = "ERROR_INVALID_HANDLE"
source = "prueba"
"""


class Esquema(unittest.TestCase):
    """Cada prueba parte de entradas válidas y cambia una sola cosa."""

    def correr(self, cambios=None, extra=None, args=("--idl", "idl", "--api", "api"), quitar=()):
        """Escribe las entradas con `cambios` {archivo: (viejo, nuevo)} y ejecuta stubgen."""
        archivos = {
            "idl/servers.toml": SERVERS,
            "idl/core/status.toml": STATUS,
            "idl/os2/svc.toml": IDL_SVC,
            "idl/core/otro.toml": IDL_OTRO,
            "idl/core/io.toml": IDL_IO,
            "api/dll.toml": API_DLL,
            "api/errors.toml": ERRORS,
        }
        for nombre, (viejo, nuevo) in (cambios or {}).items():
            self.assertIn(viejo, archivos[nombre], "el cambio no se aplica")
            archivos[nombre] = archivos[nombre].replace(viejo, nuevo, 1)
        archivos.update(extra or {})
        for nombre in quitar:
            del archivos[nombre]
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

    def rechaza(self, mensaje, cambios=None, extra=None, quitar=()):
        codigo, err = self.correr(cambios, extra, quitar=quitar)
        self.assertNotEqual(codigo, 0)
        self.assertEqual(err, mensaje)

    def test_entradas_validas(self):
        self.assertEqual(self.correr(), (0, ""))

    def test_id_de_servicio_duplicado(self):
        self.rechaza(
            "idl/os2/svc.toml:service.id: id 2 duplicado (ya en idl/core/otro.toml)",
            {"idl/os2/svc.toml": ("id = 3\nserver", "id = 2\nserver")},
        )

    def test_id_de_operacion_duplicado(self):
        self.rechaza(
            "idl/os2/svc.toml:op[get].id: id 1 duplicado",
            {"idl/os2/svc.toml": ('name = "get"\nid = 2', 'name = "get"\nid = 1')},
        )

    def test_id_de_dll_duplicado(self):
        self.rechaza(
            "api/otra.toml:dll.id: id 1 duplicado (ya en api/dll.toml)",
            extra={"api/otra.toml": '[dll]\nname = "OTRA"\nid = 1\n'},
        )

    def test_nombre_de_servicio_duplicado(self):
        self.rechaza(
            "idl/os2/svc.toml:service.name: nombre «otro» duplicado (ya en idl/core/otro.toml)",
            {"idl/os2/svc.toml": ('name = "svc"', 'name = "otro"')},
        )

    def test_nombre_de_operacion_duplicado(self):
        self.rechaza(
            "idl/os2/svc.toml:op[put].name: nombre «put» duplicado",
            {"idl/os2/svc.toml": ('name = "get"', 'name = "put"')},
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
            {"api/dll.toml": ('from = "n" },\n]\n\n[[export]]\nordinal = 11', 'from = "nada" },\n]\n\n[[export]]\nordinal = 11')},
        )

    def test_from_de_otro_tipo(self):
        # Un ptr de salida de tamaño variable se enlaza con bytes, no con u32.
        self.rechaza(
            "api/dll.toml:export[10].params[pn].from: «n» es u32 y el parámetro requiere bytes",
            {"api/dll.toml": ('size = 4, from = "n" },\n]\n\n[[export]]\nordinal = 11',
                              'size = "cb", from = "n" },\n]\n\n[[export]]\nordinal = 11')},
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
            "idl/os2/svc.toml:op[put].in[buf].max: bytes sin max",
            {"idl/os2/svc.toml": (', max = 64 }', " }")},
        )

    def test_export_sin_source(self):
        self.rechaza(
            "api/dll.toml:export[11].source: entrada sin source",
            {"api/dll.toml": ('on_bad_pointer = "error"\nsource = "prueba"\nparams = [\n  { name = "h", type = "u32", to = "h" },\n]\n\n[[export]]\nordinal = 12',
                              'on_bad_pointer = "error"\nparams = [\n  { name = "h", type = "u32", to = "h" },\n]\n\n[[export]]\nordinal = 12')},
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
            "idl/servers.toml:server[memory].name: nombre «memory» duplicado o reservado",
            {"idl/servers.toml": ('name = "console"', 'name = "memory"')},
        )

    def test_nombre_personality_reservado(self):
        self.rechaza(
            "idl/servers.toml:server[personality].name: nombre «personality» duplicado o reservado",
            {"idl/servers.toml": ('name = "console"', 'name = "personality"')},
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
            "idl/core/otro.toml:service.server: «disco» no es uno de os2, memory, console, root",
            {"idl/core/otro.toml": ('server = "memory"', 'server = "disco"')},
        )

    def test_service_server_root_valido(self):
        self.assertEqual(self.correr({"idl/core/otro.toml": ('server = "memory"', 'server = "root"')}), (0, ""))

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
        extra = {"idl2/core/eco.toml": '[service]\nname = "eco"\nid = 250\nserver = "memory"\n'}
        self.assertEqual(self.correr(extra=extra, args=args), (0, ""))
        # Un id repetido entre carpetas se detecta igual que dentro de una.
        extra = {"idl2/core/eco.toml": '[service]\nname = "eco"\nid = 2\nserver = "memory"\n'}
        codigo, err = self.correr(extra=extra, args=args)
        self.assertEqual((codigo, err), (1, "idl2/core/eco.toml:service.id: id 2 duplicado (ya en idl/core/otro.toml)"))

    # Enmienda S8 (D-124, D-125): max_handles e implements.

    def test_max_handles_fuera_de_rango(self):
        self.rechaza(
            "idl/servers.toml:limits.max_handles: 2 fuera del rango 3..65536",
            {"idl/servers.toml": ("task_untyped_bits = 22", "task_untyped_bits = 22\nmax_handles = 2")},
        )

    def test_implements_de_un_protocolo_inexistente(self):
        self.rechaza(
            "idl/servers.toml:server[console].implements: «disco» no es un protocolo de la IDL",
            {"idl/servers.toml": ('implements = ["io"]', 'implements = ["io", "disco"]')},
        )

    def test_implements_de_un_servicio_que_no_es_protocolo(self):
        self.rechaza(
            "idl/servers.toml:server[console].implements: «otro» no es un protocolo de la IDL",
            {"idl/servers.toml": ('implements = ["io"]', 'implements = ["io", "otro"]')},
        )


class EsquemaS8(unittest.TestCase):
    """Casos de R1 de la enmienda S8 que deben fallar (D-125, D-126, D-128 a D-130)."""

    correr = Esquema.correr
    rechaza = Esquema.rechaza

    # División core/os2 (D-130).

    def test_id_1_retirado(self):
        self.rechaza(
            "idl/core/otro.toml:service.id: id 1 retirado (era «handle», D-126)",
            {"idl/core/otro.toml": ("id = 2\nserver", "id = 1\nserver")},
        )

    def test_servicio_fuera_de_core_y_os2(self):
        self.rechaza(
            "idl/viejo.toml:-: servicio fuera de core/ y os2/ (D-130)",
            extra={"idl/viejo.toml": '[service]\nname = "viejo"\nid = 20\nserver = "memory"\n'},
        )

    def test_core_en_la_personalidad(self):
        self.rechaza(
            "idl/core/otro.toml:service.server: un servicio de core/ no va en la personalidad «os2» (D-130)",
            {"idl/core/otro.toml": ('server = "memory"', 'server = "os2"')},
        )

    def test_os2_en_otro_servidor(self):
        self.rechaza(
            'idl/os2/svc.toml:service.server: un servicio de os2/ usa server = "personality" (D-130)',
            {"idl/os2/svc.toml": ('server = "personality"', 'server = "memory"')},
        )

    def test_os2_sin_personalidad(self):
        self.rechaza(
            "idl/os2/svc.toml:service.server: ningún servidor tiene personality",
            {"idl/servers.toml": ("personality = true\n", "")},
        )

    def test_personality_en_core(self):
        self.rechaza(
            "idl/core/otro.toml:service.server: «personality» no es uno de os2, memory, console, root",
            {"idl/core/otro.toml": ('server = "memory"', 'server = "personality"')},
        )

    def test_status_en_os2(self):
        self.rechaza(
            "idl/os2/status.toml:-: status.toml va en core/",
            extra={"idl/os2/status.toml": STATUS},
        )

    # Estados (D-128).

    def test_sin_status(self):
        self.rechaza("core/status.toml:-: no existe", quitar=("idl/core/status.toml",))

    def test_status_sin_estado_usado(self):
        self.rechaza(
            "idl/core/status.toml:status: falta «INTERNAL», que usa el código generado",
            {"idl/core/status.toml": ('[[status]]\nname = "INTERNAL"\nvalue = 11\ndescription = "error interno"\n', "")},
        )

    def test_ok_distinto_de_cero(self):
        self.rechaza(
            "idl/core/status.toml:status[OK].value: OK debe valer 0",
            {"idl/core/status.toml": ('name = "OK"\nvalue = 0', 'name = "OK"\nvalue = 99')},
        )

    def test_valor_de_estado_duplicado(self):
        self.rechaza(
            "idl/core/status.toml:status[NO_MEMORY].value: valor 0 duplicado (ya en status[OK])",
            {"idl/core/status.toml": ('name = "NO_MEMORY"\nvalue = 1', 'name = "NO_MEMORY"\nvalue = 0')},
        )

    def test_core_sin_errors(self):
        self.rechaza(
            "idl/core/otro.toml:op[nada].errors: una operación de core/ declara sus estados",
            {"idl/core/otro.toml": ("errors = []\n", "")},
        )

    def test_errors_desconocido(self):
        self.rechaza(
            "idl/core/otro.toml:op[nada].errors: «ROTO» no es uno de OK, NO_MEMORY, INVALID_ARGUMENT, "
            "QUOTA_EXCEEDED, NOT_SUPPORTED, INTERNAL, INVALID_HANDLE",
            {"idl/core/otro.toml": ("errors = []", 'errors = ["ROTO"]')},
        )

    def test_errors_con_ok(self):
        self.rechaza(
            "idl/core/otro.toml:op[nada].errors: OK no es un error",
            {"idl/core/otro.toml": ("errors = []", 'errors = ["OK"]')},
        )

    # errors en os2/: APIRET de errors.toml (precisión de D-128, enmienda de R1).

    def test_os2_sin_errors(self):
        self.rechaza(
            "idl/os2/svc.toml:op[get].errors: una operación de os2/ con respuesta declara sus APIRET",
            {"idl/os2/svc.toml": ('reply = true\nerrors = []\nin = [\n  { name = "h", type = "u32" },\n]\n',
                                  'reply = true\nin = [\n  { name = "h", type = "u32" },\n]\n')},
        )

    def test_os2_errors_desconocido(self):
        self.rechaza(
            "idl/os2/svc.toml:op[get].errors: «ERROR_X» no es uno de ERROR_INVALID_ADDRESS, ERROR_INVALID_FUNCTION, "
            "ERROR_INVALID_HANDLE, ERROR_INVALID_PARAMETER",
            {"idl/os2/svc.toml": ("errors = []", 'errors = ["ERROR_X"]')},
        )

    def test_os2_errors_con_un_estado_neutro(self):
        self.rechaza(
            "idl/os2/svc.toml:op[get].errors: «INVALID_HANDLE» no es uno de ERROR_INVALID_ADDRESS, "
            "ERROR_INVALID_FUNCTION, ERROR_INVALID_HANDLE, ERROR_INVALID_PARAMETER",
            {"idl/os2/svc.toml": ("errors = []", 'errors = ["INVALID_HANDLE"]')},
        )

    def test_core_errors_con_un_apiret(self):
        self.rechaza(
            "idl/core/otro.toml:op[nada].errors: «ERROR_INVALID_HANDLE» no es uno de OK, NO_MEMORY, "
            "INVALID_ARGUMENT, QUOTA_EXCEEDED, NOT_SUPPORTED, INTERNAL, INVALID_HANDLE",
            {"idl/core/otro.toml": ("errors = []", 'errors = ["ERROR_INVALID_HANDLE"]')},
        )

    # Completitud de la traducción (D-128).

    def test_estado_sin_traduccion(self):
        # QUOTA_EXCEEDED no tiene traducción por omisión: la API debe declararla.
        self.rechaza(
            "api/dll.toml:export[12].status_map: falta la traducción de «QUOTA_EXCEEDED» (io.write)",
            {"idl/core/io.toml": ('errors = ["INVALID_HANDLE"]', 'errors = ["INVALID_HANDLE", "QUOTA_EXCEEDED"]')},
        )

    def test_estado_traducido_por_la_api(self):
        cambios = {
            "idl/core/io.toml": ('errors = ["INVALID_HANDLE"]', 'errors = ["INVALID_HANDLE", "QUOTA_EXCEEDED"]'),
            "api/dll.toml": ('op = "io.write"', 'op = "io.write"\nstatus_map = { QUOTA_EXCEEDED = "ERROR_INVALID_PARAMETER" }'),
        }
        self.assertEqual(self.correr(cambios), (0, ""))

    def test_implicito_sin_traduccion(self):
        # INVALID_ARGUMENT y NOT_SUPPORTED sin declarar no se traducen: para el
        # cliente son un error interno (enmienda de R1).
        quita = ('[[status_map]]\nstatus = "INVALID_ARGUMENT"\napiret = "ERROR_INVALID_PARAMETER"\nsource = "prueba"\n\n'
                 '[[status_map]]\nstatus = "NOT_SUPPORTED"\napiret = "ERROR_INVALID_FUNCTION"\nsource = "prueba"\n', "")
        self.assertEqual(self.correr({"api/errors.toml": quita}), (0, ""))
        # Declarado, en cambio, sí exige traducción.
        cambios = {"api/errors.toml": quita,
                   "idl/core/io.toml": ('errors = ["INVALID_HANDLE"]', 'errors = ["INVALID_HANDLE", "NOT_SUPPORTED"]')}
        codigo, err = self.correr(cambios)
        self.assertEqual((codigo, err), (1, "api/dll.toml:export[12].status_map: falta la traducción de "
                                            "«NOT_SUPPORTED» (io.write)"))

    def test_internal_no_requiere_traduccion(self):
        cambio = ('errors = ["INVALID_HANDLE"]', 'errors = ["INVALID_HANDLE", "INTERNAL"]')
        self.assertEqual(self.correr({"idl/core/io.toml": cambio}), (0, ""))

    def test_status_map_de_internal(self):
        self.rechaza(
            "api/dll.toml:export[12].status_map.INTERNAL: INTERNAL no se traduce a APIRET (D-128)",
            {"api/dll.toml": ('op = "io.write"', 'op = "io.write"\nstatus_map = { INTERNAL = "ERROR_INVALID_PARAMETER" }')},
        )

    def test_status_map_de_estado_implicito(self):
        self.rechaza(
            "api/dll.toml:export[12].status_map: «INVALID_ARGUMENT» no es un estado que pueda recibir io.write",
            {"api/dll.toml": ('op = "io.write"', 'op = "io.write"\nstatus_map = { INVALID_ARGUMENT = "ERROR_INVALID_PARAMETER" }')},
        )

    def test_status_map_de_estado_inalcanzable(self):
        self.rechaza(
            "api/dll.toml:export[12].status_map: «NO_MEMORY» no es un estado que pueda recibir io.write",
            {"api/dll.toml": ('op = "io.write"', 'op = "io.write"\nstatus_map = { NO_MEMORY = "ERROR_INVALID_PARAMETER" }')},
        )

    def test_status_map_en_os2(self):
        self.rechaza(
            "api/dll.toml:export[11].status_map: status_map solo se admite con una operación de core/",
            {"api/dll.toml": ('op = "svc.get"', 'op = "svc.get"\nstatus_map = { INVALID_HANDLE = "ERROR_INVALID_HANDLE" }')},
        )

    def test_status_map_por_omision_de_internal(self):
        self.rechaza(
            "api/errors.toml:status_map[INTERNAL].status: INTERNAL no se traduce a APIRET (D-128)",
            {"api/errors.toml": ('status = "NOT_SUPPORTED"', 'status = "INTERNAL"')},
        )

    def test_status_map_con_apiret_desconocido(self):
        self.rechaza(
            "api/errors.toml:status_map[NOT_SUPPORTED].apiret: «ERROR_X» no es uno de ERROR_INVALID_ADDRESS, "
            "ERROR_INVALID_FUNCTION, ERROR_INVALID_HANDLE, ERROR_INVALID_PARAMETER",
            {"api/errors.toml": ('apiret = "ERROR_INVALID_FUNCTION"', 'apiret = "ERROR_X"')},
        )

    def test_status_map_sin_source(self):
        self.rechaza(
            "api/errors.toml:status_map[INVALID_HANDLE].source: entrada sin source",
            {"api/errors.toml": ('apiret = "ERROR_INVALID_HANDLE"\nsource = "prueba"', 'apiret = "ERROR_INVALID_HANDLE"')},
        )

    # Protocolos, implements y route (D-123, D-125).

    def test_protocolo_sin_implementadores(self):
        self.rechaza(
            "idl/core/io.toml:service.protocol: el protocolo «io» no tiene implementadores",
            {"idl/servers.toml": ('implements = ["io"]\n', "")},
        )

    def test_protocolo_con_server(self):
        self.rechaza(
            "idl/core/io.toml:service: lleva server o protocol = true, uno de los dos",
            {"idl/core/io.toml": ("protocol = true", 'protocol = true\nserver = "console"')},
        )

    def test_servicio_sin_server_ni_protocolo(self):
        self.rechaza(
            "idl/core/otro.toml:service: lleva server o protocol = true, uno de los dos",
            {"idl/core/otro.toml": ('server = "memory"\n', "")},
        )

    def test_protocolo_en_os2(self):
        self.rechaza(
            "idl/os2/p.toml:service.protocol: un protocolo va en core/",
            extra={"idl/os2/p.toml": '[service]\nname = "p"\nid = 30\nprotocol = true\n'},
        )

    def test_route_fuera_de_un_protocolo(self):
        extra = {"idl/core/r.toml": '[service]\nname = "r"\nid = 30\nserver = "memory"\n\n[[op]]\nname = "x"\n'
                                    'id = 1\nreply = true\nroute = "h"\nerrors = ["INVALID_HANDLE"]\n'
                                    'in = [ { name = "h", type = "handle" } ]\n'}
        self.rechaza("idl/core/r.toml:op[x].route: route solo se admite en un servicio con protocol = true",
                     extra=extra)

    def test_route_a_una_entrada_que_no_es_handle(self):
        self.rechaza(
            "idl/core/io.toml:op[write].route: «buf» no es una entrada handle",
            {"idl/core/io.toml": ('route = "h"', 'route = "buf"')},
        )

    def test_route_sin_invalid_handle(self):
        self.rechaza(
            "idl/core/io.toml:op[write].errors: una operación con route declara INVALID_HANDLE (D-123)",
            {"idl/core/io.toml": ('errors = ["INVALID_HANDLE"]', "errors = []")},
        )

    def test_handle_de_route_desde_un_ptr(self):
        self.rechaza(
            "api/dll.toml:export[12].params[h].to: un handle se completa desde un parámetro u32, no desde un ptr",
            {"api/dll.toml": ('{ name = "h",  type = "u32", to = "h" },\n  { name = "p",  type = "ptr", dir = "in", size = "cb", to = "buf" },\n  { name = "cb", type = "u32" },\n  { name = "pn", type = "ptr", dir = "out", size = 4, from = "n", range_error',
                              '{ name = "h",  type = "ptr", dir = "in", size = 4, to = "h" },\n  { name = "p",  type = "ptr", dir = "in", size = "cb", to = "buf" },\n  { name = "cb", type = "u32" },\n  { name = "pn", type = "ptr", dir = "out", size = 4, from = "n", range_error')},
        )

    def test_handle_desde_i32(self):
        self.rechaza(
            "api/dll.toml:export[12].params[h].to: «h» es handle y el parámetro i32 no se convierte a él",
            {"api/dll.toml": ('{ name = "h",  type = "u32", to = "h" },\n  { name = "p",  type = "ptr", dir = "in", size = "cb", to = "buf" },\n  { name = "cb", type = "u32" },\n  { name = "pn", type = "ptr", dir = "out", size = 4, from = "n", range_error',
                              '{ name = "h",  type = "i32", to = "h" },\n  { name = "p",  type = "ptr", dir = "in", size = "cb", to = "buf" },\n  { name = "cb", type = "u32" },\n  { name = "pn", type = "ptr", dir = "out", size = 4, from = "n", range_error')},
        )

    def _cerrar(self, errores, capa="core", servidor="memory"):
        extra = {f"idl/{capa}/c.toml": f'[service]\nname = "c"\nid = 32\nserver = "{servidor}"\n\n[[op]]\n'
                                       f'name = "close"\nid = 1\nreply = true\nerrors = {errores}\n'
                                       'in = [ { name = "h", type = "handle" } ]\n',
                 "api/c.toml": '[dll]\nname = "CDLL"\nid = 3\n\n[[export]]\nordinal = 1\nname = "C"\n'
                               'kind = "remote"\nop = "c.close"\non_bad_pointer = "error"\nsource = "prueba"\n'
                               'params = [ { name = "hFile", type = "u32", to = "h" } ]\n'}
        return extra

    def test_handle_por_cache_sin_invalid_handle(self):
        self.rechaza("api/c.toml:export[1].params[hFile].to: completar «h» con la caché exige que c.close "
                     "declare INVALID_HANDLE", extra=self._cerrar("[]"))

    def test_handle_por_cache_con_invalid_handle(self):
        self.assertEqual(self.correr(extra=self._cerrar('["INVALID_HANDLE"]')), (0, ""))

    def test_handle_por_cache_en_os2(self):
        self.rechaza("api/c.toml:export[1].params[hFile].to: un handle se completa con la caché solo en una "
                     "operación de core/", extra=self._cerrar("[]", "os2", "personality"))

    def test_invalidates_de_una_entrada_que_no_es_handle(self):
        self.rechaza(
            "idl/core/io.toml:op[write].invalidates: «buf» no es una entrada handle",
            {"idl/core/io.toml": ('route = "h"', 'route = "h"\ninvalidates = "buf"')},
        )

    # Transporte y tipos (D-127).

    def test_bytes_sin_fragment_mayor_que_gen_max_bytes(self):
        self.rechaza(
            "idl/os2/svc.toml:op[put].in[buf].max: 441 supera gen_max_bytes() = 440 y la operación no lleva fragment",
            {"idl/os2/svc.toml": ("max = 64", "max = 441")},
        )

    def test_bytes_con_fragment_puede_superar_gen_max_bytes(self):
        cambio = ('max = 64 },\n]\nout = [\n  { name = "n", type = "size" }',
                  'max = 65536 },\n]\nout = [\n  { name = "n", type = "size" }')
        cambio2 = ('route = "h"', 'route = "h"\nfragment = { sum = "n" }')
        self.assertEqual(self.correr({"idl/core/io.toml": cambio}), (1, "idl/core/io.toml:op[write].in[buf].max: "
                                                                      "65536 supera gen_max_bytes() = 440 y la "
                                                                      "operación no lleva fragment"))
        texto = IDL_IO.replace(*cambio).replace(*cambio2)
        self.assertEqual(self.correr(extra={"idl/core/io.toml": texto}), (0, ""))

    def test_fragment_sum_de_tipo_u64(self):
        texto = IDL_IO.replace('route = "h"', 'route = "h"\nfragment = { sum = "n" }').replace(
            '{ name = "n", type = "size" }', '{ name = "n", type = "u64" }')
        self.rechaza(
            "idl/core/io.toml:op[write].fragment.sum: «n» no es una salida u32 o size",
            extra={"idl/core/io.toml": texto},
        )

    def test_tipo_desconocido(self):
        self.rechaza(
            "idl/core/io.toml:op[write].out[n].type: «u16» no es uno de u32, i32, u64, vaddr, size, offset, objid, "
            "handle, procid, instant, duration, status, bytes",
            {"idl/core/io.toml": ('{ name = "n", type = "size" }', '{ name = "n", type = "u16" }')},
        )

    # Conversiones de ancho (D-129).

    def test_reduccion_sin_range_error(self):
        self.rechaza(
            "api/dll.toml:export[12].params[pn].range_error: «n» es size: reducir a 32 bits requiere range_error",
            {"api/dll.toml": (', range_error = "ERROR_INVALID_PARAMETER"', "")},
        )

    def test_range_error_sin_reduccion(self):
        self.rechaza(
            "api/dll.toml:export[10].params[pn].range_error: «n» es u32: no hay reducción",
            {"api/dll.toml": ('size = 4, from = "n" },\n]\n\n[[export]]\nordinal = 11',
                              'size = 4, from = "n", range_error = "ERROR_INVALID_PARAMETER" },\n]\n\n[[export]]\nordinal = 11')},
        )

    def test_range_error_internal(self):
        # INTERNAL: la salida fuera de rango contradice el contrato (enmienda de R1).
        cambio = ('range_error = "ERROR_INVALID_PARAMETER"', 'range_error = "INTERNAL"')
        self.assertEqual(self.correr({"api/dll.toml": cambio}), (0, ""))

    def test_range_error_desconocido(self):
        self.rechaza(
            "api/dll.toml:export[12].params[pn].range_error: «ERROR_X» no es uno de ERROR_INVALID_ADDRESS, "
            "ERROR_INVALID_FUNCTION, ERROR_INVALID_HANDLE, ERROR_INVALID_PARAMETER, INTERNAL",
            {"api/dll.toml": ('range_error = "ERROR_INVALID_PARAMETER"', 'range_error = "ERROR_X"')},
        )

    def test_u32_a_offset_no_se_convierte(self):
        extra = {"idl/core/s.toml": '[service]\nname = "s"\nid = 31\nserver = "memory"\n\n[[op]]\nname = "x"\n'
                                    'id = 1\nreply = true\nerrors = []\nin = [ { name = "o", type = "offset" } ]\n',
                 "api/s.toml": '[dll]\nname = "SDLL"\nid = 2\n\n[[export]]\nordinal = 1\nname = "S"\n'
                               'kind = "remote"\nop = "s.x"\non_bad_pointer = "error"\nsource = "prueba"\n'
                               'params = [ { name = "v", type = "u32", to = "o" } ]\n'}
        self.rechaza("api/s.toml:export[1].params[v].to: «o» es offset y el parámetro u32 no se convierte a él",
                     extra=extra)

    # Tablas de valores y de bits (D-129).

    def _tabla(self, param):
        extra = {"idl/core/s.toml": '[service]\nname = "s"\nid = 31\nserver = "memory"\n\n[[op]]\nname = "x"\n'
                                    'id = 1\nreply = true\nerrors = []\nin = [ { name = "w", type = "u32" } ]\n'
                                    'out = [ { name = "c", type = "u32" } ]\n',
                 "api/s.toml": '[dll]\nname = "SDLL"\nid = 2\n\n[[export]]\nordinal = 1\nname = "S"\n'
                               'kind = "remote"\nop = "s.x"\non_bad_pointer = "error"\nsource = "prueba"\n'
                               f'params = [ {param} ]\n'}
        return extra

    def test_values_sin_else(self):
        extra = self._tabla('{ name = "v", type = "u32", to = "w", values = { tabla = [[0, 1]], source = "x" } }, '
                            '{ name = "p", type = "ptr", dir = "out", size = 4, from = "c" }')
        self.rechaza("api/s.toml:export[1].params[v].values.else: falta la clave obligatoria", extra=extra)

    def test_values_sin_source(self):
        extra = self._tabla('{ name = "v", type = "u32", to = "w", values = { tabla = [[0, 1]], else = "ERROR_INVALID_PARAMETER" } }, '
                            '{ name = "p", type = "ptr", dir = "out", size = 4, from = "c" }')
        self.rechaza("api/s.toml:export[1].params[v].values.source: falta la clave obligatoria", extra=extra)

    def test_values_con_fila_repetida(self):
        extra = self._tabla('{ name = "v", type = "u32", to = "w", values = { tabla = [[0, 1], [0, 2]], else = "ERROR_INVALID_PARAMETER", source = "x" } }, '
                            '{ name = "p", type = "ptr", dir = "out", size = 4, from = "c" }')
        self.rechaza("api/s.toml:export[1].params[v].values.tabla: 0 repetido", extra=extra)

    def test_values_y_bits_a_la_vez(self):
        extra = self._tabla('{ name = "v", type = "u32", to = "w", values = { tabla = [], else = "ERROR_INVALID_PARAMETER", source = "x" }, bits = { tabla = [], else = "ERROR_INVALID_PARAMETER", source = "x" } }, '
                            '{ name = "p", type = "ptr", dir = "out", size = 4, from = "c" }')
        self.rechaza("api/s.toml:export[1].params[v].bits: un parámetro lleva values o bits, no los dos", extra=extra)

    def test_bits_de_entrada_sin_else(self):
        extra = self._tabla('{ name = "v", type = "u32", to = "w", bits = { tabla = [[0, 1]], source = "x" } }, '
                            '{ name = "p", type = "ptr", dir = "out", size = 4, from = "c" }')
        self.rechaza("api/s.toml:export[1].params[v].bits.else: una tabla de entrada declara el APIRET de los "
                     "valores sin fila", extra=extra)

    def test_bits_de_salida_con_else(self):
        extra = self._tabla('{ name = "v", type = "u32", to = "w" }, '
                            '{ name = "p", type = "ptr", dir = "out", size = 4, from = "c", bits = { tabla = [], else = "ERROR_INVALID_PARAMETER", source = "x" } }')
        self.rechaza("api/s.toml:export[1].params[p].bits.else: una tabla de bits de salida descarta los bits sin "
                     "fila y no lleva else", extra=extra)

    def test_bit_fuera_de_rango(self):
        extra = self._tabla('{ name = "v", type = "u32", to = "w", bits = { tabla = [[32, 1]], else = "ERROR_INVALID_PARAMETER", source = "x" } }, '
                            '{ name = "p", type = "ptr", dir = "out", size = 4, from = "c" }')
        self.rechaza("api/s.toml:export[1].params[v].bits.tabla[0]: 32 fuera del rango 0..31", extra=extra)

    def test_else_internal_en_una_entrada(self):
        extra = self._tabla('{ name = "v", type = "u32", to = "w", values = { tabla = [[0, 1]], else = "INTERNAL", source = "x" } }, '
                            '{ name = "p", type = "ptr", dir = "out", size = 4, from = "c" }')
        self.rechaza("api/s.toml:export[1].params[v].values.else: INTERNAL solo se admite en una salida: una "
                     "entrada la elige el invitado", extra=extra)

    def test_else_internal_en_una_salida(self):
        extra = self._tabla('{ name = "v", type = "u32", to = "w" }, '
                            '{ name = "p", type = "ptr", dir = "out", size = 4, from = "c", values = { tabla = [[0, 1]], else = "INTERNAL", source = "x" } }')
        self.assertEqual(self.correr(extra=extra), (0, ""))

    def test_tablas_validas(self):
        extra = self._tabla('{ name = "v", type = "u32", to = "w", bits = { tabla = [[0, 1], [3, 2]], else = "ERROR_INVALID_PARAMETER", source = "x" } }, '
                            '{ name = "p", type = "ptr", dir = "out", size = 4, from = "c", values = { tabla = [[0, 1]], else = "ERROR_INVALID_PARAMETER", source = "x" } }')
        self.assertEqual(self.correr(extra=extra), (0, ""))

    # Regla de valor especial (D-129).

    def test_special_valido(self):
        cambios = {"api/dll.toml": ('op = "svc.get"', 'op = "svc.get"\nspecial = [{ param = "h", value = 0xFFFF, op = "otro.nada" }]')}
        self.assertEqual(self.correr(cambios), (0, ""))

    def test_special_con_op_con_entradas(self):
        self.rechaza(
            "api/dll.toml:export[11].special[0].op: «svc.get» debe responder y no tener entradas ni salidas",
            {"api/dll.toml": ('op = "svc.get"', 'op = "svc.get"\nspecial = [{ param = "h", value = 0xFFFF, op = "svc.get" }]')},
        )

    def test_special_de_un_parametro_inexistente(self):
        self.rechaza(
            "api/dll.toml:export[11].special[0].param: «x» no es un parámetro u32 de la API",
            {"api/dll.toml": ('op = "svc.get"', 'op = "svc.get"\nspecial = [{ param = "x", value = 1, op = "otro.nada" }]')},
        )

    def test_special_de_op_inexistente(self):
        self.rechaza(
            "api/dll.toml:export[11].special[0].op: op «otro.nunca» no existe",
            {"api/dll.toml": ('op = "svc.get"', 'op = "svc.get"\nspecial = [{ param = "h", value = 1, op = "otro.nunca" }]')},
        )


if __name__ == "__main__":
    unittest.main()
