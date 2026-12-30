"""Tests of the stubgen changes of Spec H10, H10b: the map of drive letters
of an image (D-288 and its precision of 18 December 2026; D-344, 7), with
D-288 as the default; and the operation files.list (D-344, 4), with the
callers of the files service declared per operation. They run on the real
idl/ and api/, changing one thing per test."""

import unittest

from test_h10a import FILES, LIBPATH, generar

TABLA = "roottask/gen_boot_table.c"


def letras(texto):
    """The letters of gen_drive_volume and their volumes, from the generated table."""
    inicio = texto.index("gen_drive_volume[GEN_DRIVES] = {")
    filas = texto[inicio:texto.index("};", inicio)].splitlines()[1:]
    r = {}
    for i, fila in enumerate(filas):
        valor = fila.strip().split(",")[0]
        if valor != "0":
            r[chr(65 + i)] = valor.strip('"')
    return r


class Unidades(unittest.TestCase):
    def test_sin_drives_es_d288(self):
        codigo, err, t = generar(leer=(TABLA, "roottask/gen_boot_table.h"))
        self.assertEqual((codigo, err), (0, ""))
        self.assertEqual(letras(t[TABLA]), {"C": "ram", "D": "bootfs", "E": "disk"})
        self.assertIn("#define GEN_DRIVES 26u", t["roottask/gen_boot_table.h"])

    def test_imagen_de_contraste(self):
        # C: and E: on the FAT volume, D: the bootfs: two letters on one volume.
        codigo, err, t = generar(("idl/servers.toml", LIBPATH,
                                  LIBPATH + '\ndrives = { C = "disk", D = "bootfs", E = "disk" }'), leer=(TABLA,))
        self.assertEqual((codigo, err), (0, ""))
        self.assertEqual(letras(t[TABLA]), {"C": "disk", "D": "bootfs", "E": "disk"})

    def test_drives_invalidos(self):
        malos = {
            'drives = { D = "bootfs" }': "falta C:",
            'drives = { C = "ram", c = "disk" }': "letra mayúscula",
            'drives = { C = "ram", D = "Bootfs" }': "drives.D",
            'drives = { C = "volumenlargo" }': "drives.C",
            'drives = {}': "tabla no vacía",
            'drives = { C = "a", D = "b", E = "c", F = "d", G = "e", H = "f", I = "g", J = "h", K = "i" }': "a lo más 8",
        }
        for malo, mensaje in malos.items():
            codigo, err, _ = generar(("idl/servers.toml", LIBPATH, LIBPATH + "\n" + malo))
            self.assertNotEqual(codigo, 0, malo)
            self.assertIn(mensaje, err, malo)

    def test_drives_solo_en_la_personalidad(self):
        codigo, err, _ = generar(("idl/servers.toml", FILES, FILES + 'drives = { C = "ram" }\n'))
        self.assertNotEqual(codigo, 0)
        self.assertIn("drives solo se admite en el servidor con personality", err)


class Enumeracion(unittest.TestCase):
    def test_list_sin_callers(self):
        codigo, err, t = generar(leer=("client/gen_files_client.h", "servers/files/gen_files_demux.h"))
        self.assertEqual((codigo, err), (0, ""))
        self.assertIn("enum os_status gen_files_list(uint32_t server, os_procid_t proc, uint32_t hold,", t["client/gen_files_client.h"])
        self.assertIn("kal42_ipc_files_list(", t["servers/files/gen_files_demux.h"])


if __name__ == "__main__":
    unittest.main()
