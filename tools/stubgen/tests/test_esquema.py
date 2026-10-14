"""Pruebas de R1: stubgen rechaza cada entrada inválida con `archivo:clave: motivo`."""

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

    def correr(self, cambios=None, extra=None):
        """Escribe las entradas con `cambios` {archivo: (viejo, nuevo)} y ejecuta stubgen."""
        archivos = {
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
                [sys.executable, str(STUBGEN), "--idl", "idl", "--api", "api"],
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


if __name__ == "__main__":
    unittest.main()
