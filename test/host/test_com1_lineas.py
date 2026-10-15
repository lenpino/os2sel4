"""Pruebas en el host del recorte de líneas de COM1 (Spec S7, R6)."""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))

import com1_lineas as c  # noqa: E402

CRLF = b"\r\n"


def registro(firmware=b"Booting from ROM..", peer_primero=0):
    """Registro válido: s7peer escribe peer_primero líneas antes de «S7 hola»."""
    b = [c.LINEA_B + CRLF] * c.LINEAS_POR_PROCESO
    a = [c.LINEA_A + CRLF] * c.LINEAS_POR_PROCESO
    cuerpo = b[:peer_primero] + [c.HOLA + CRLF, c.L440 + CRLF]
    resto_b = b[peer_primero:]
    for i, linea in enumerate(a):  # intercaladas
        cuerpo.append(linea)
        if i < len(resto_b):
            cuerpo.append(resto_b[i])
    cuerpo += resto_b[len(a):]
    return firmware + c.SALUDO + CRLF + b"".join(cuerpo)


class Com1(unittest.TestCase):
    def test_valido(self):
        self.assertIsNone(c.verificar(registro()))
        self.assertIsNone(c.verificar(registro(firmware=b"")))
        self.assertIsNone(c.verificar(registro(peer_primero=3)))
        self.assertEqual(len(c.L440) + 2, 440)
        self.assertEqual(len(c.LINEA_A) + 2, 400)

    def test_firmware_se_descarta(self):
        self.assertIsNone(c.verificar(registro(firmware=b"\x1bc\x1b[2JSeaBIOS\r\n\n")))

    def test_sin_saludo(self):
        self.assertIn("falta", c.verificar(registro().replace(c.SALUDO, b"S7 consolx")))

    def test_linea_cortada(self):
        r = registro().replace(c.LINEA_A + CRLF, c.LINEA_A[:200] + CRLF, 1)
        self.assertIn("incompleta", c.verificar(r))

    def test_intercalado_dentro_de_linea(self):
        a = c.LINEA_A + CRLF
        r = registro().replace(a, a[:100] + c.LINEA_B + CRLF + a[100:], 1)
        self.assertIsNotNone(c.verificar(r))

    def test_otro_relleno(self):
        r = registro().replace(c.LINEA_B, c.LINEA_B[:-1] + b"A", 1)
        self.assertIn("relleno", c.verificar(r))

    def test_byte_extra_entre_lineas(self):
        r = registro().replace(c.HOLA + CRLF, c.HOLA + CRLF + b"\n", 1)
        self.assertIn("inesperada", c.verificar(r))

    def test_final_incompleto(self):
        self.assertIn("completa", c.verificar(registro() + b"S7"))

    def test_faltan_lineas(self):
        r = registro().replace(c.LINEA_B + CRLF, b"", 1)
        self.assertIn("S7 B", c.verificar(r))

    def test_orden_de_s7test(self):
        r = registro()
        r = r.replace(c.HOLA + CRLF, b"").replace(c.L440 + CRLF, c.L440 + CRLF + c.HOLA + CRLF)
        self.assertIn("antes", c.verificar(r))

    def test_depuracion_en_com1(self):
        self.assertIn("S3", c.verificar(b"S3 servidor memory listo\r\n" + registro(firmware=b"")))
        self.assertIn("S3", c.verificar(registro() + b"S3 FALLA x\r\n"))


if __name__ == "__main__":
    unittest.main()
