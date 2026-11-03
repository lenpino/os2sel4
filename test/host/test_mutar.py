"""Tests of the mutator of N2 (Spec SQ, R6; D-233): the operators, the masking
of comments and strings, the restriction to a function, and a negative control
that runs mutants against a small module: a test that checks the boundary
kills the mutants of the comparison, a weak test lets them survive."""

import shutil
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(RAIZ / "scripts"))
import mutar as m  # noqa: E402


def operadores(texto, funciones=None):
    return sorted((texto[a:b], r, op) for a, b, r, op in m.mutants_of(texto, funciones))


class Operadores(unittest.TestCase):
    def test_comparaciones(self):
        self.assertEqual(operadores("int f(int a) { return a < 3; }"),
                         [("3", "4", "LIM"), ("<", "<=", "REL")])
        self.assertEqual({o for _, _, o in operadores("if (a >= b && c != d || e == f) {}")}, {"REL"})
        self.assertEqual([r for _, r, _ in operadores("if (a >= b && c != d || e == f) {}")], ["==", "!=", ">"])

    def test_no_son_comparaciones(self):
        self.assertEqual(operadores("x = a << 2; y = p->q; z = a >> 1; w = (a <<= 1);"), [])

    def test_liberacion_eliminada(self):
        self.assertEqual(operadores("void f(void) { free(p); liberar_pagina(a, b); x = free_count(); }"),
                         [("free(p);", ";", "DEL"), ("liberar_pagina(a, b);", ";", "DEL")])

    def test_codigos_de_retorno(self):
        self.assertEqual(operadores("int f(void) { if (a) return 0; if (b) return -1; return 1; }"),
                         [("-1", "0", "RET"), ("0", "1", "RET"), ("1", "0", "RET")])
        self.assertEqual(operadores("enum os_status f(void) { if (a) return OS_NO_MEMORY; return OS_OK; }"),
                         [("OS_NO_MEMORY", "OS_OK", "RET"), ("OS_OK", "OS_INTERNAL", "RET")])

    def test_comentarios_cadenas_y_preprocesador(self):
        texto = '/* a < b */ // c == d\nconst char *s = "x < y";\n#define M(a) ((a) < 1)\n#include <stdint.h>\n'
        self.assertEqual(operadores(texto), [])

    def test_solo_una_funcion(self):
        texto = "int f(int a)\n{\n    return a < 1;\n}\n\nint g(int a)\n{\n    return a > 2;\n}\n"
        self.assertEqual({t for t, _, _ in operadores(texto, ["g"])}, {">", "2"})

    def test_aplicar_y_linea(self):
        texto = "int f(int a)\n{\n    return a < 1;\n}\n"
        mutante = [x for x in m.mutants_of(texto) if x[3] == "REL"][0]
        self.assertEqual(m.line_of(texto, mutante[0]), 3)
        self.assertIn("a <= 1", m.apply(texto, mutante))


MODULO = "int dentro(int a, int limite) { return a < limite; }\n"
PRUEBA_FUERTE = '#include "modulo.c"\nint main(void) { return !(dentro(2, 3) && !dentro(3, 3) && !dentro(4, 3)); }\n'
PRUEBA_DEBIL = '#include "modulo.c"\nint main(void) { return !dentro(2, 3); }\n'


class ControlNegativo(unittest.TestCase):
    def setUp(self):
        self.dir = Path(tempfile.mkdtemp(dir=RAIZ / "out", prefix="gen-prueba-mutar-"))

    def tearDown(self):
        shutil.rmtree(self.dir, ignore_errors=True)

    def estado(self, prueba, modulo=MODULO):
        (self.dir / "modulo.c").write_text(modulo)
        (self.dir / "prueba.c").write_text(prueba)
        return m.evaluate(["gcc", "-Wall", "-Werror", "-o", "prueba", "prueba.c"], ["./prueba"], self.dir)

    def test_la_prueba_fuerte_mata_el_mutante_de_frontera(self):
        mutado = m.apply(MODULO, [x for x in m.mutants_of(MODULO) if x[3] == "REL"][0])
        self.assertEqual(self.estado(PRUEBA_FUERTE, mutado), "muerto")

    def test_la_prueba_debil_deja_sobrevivir_el_mutante(self):
        mutado = m.apply(MODULO, [x for x in m.mutants_of(MODULO) if x[3] == "REL"][0])
        self.assertEqual(self.estado(PRUEBA_DEBIL, mutado), "sobreviviente")

    def test_sin_mutar_las_dos_pasan(self):
        self.assertEqual(self.estado(PRUEBA_FUERTE), "sobreviviente")
        self.assertEqual(self.estado(PRUEBA_DEBIL), "sobreviviente")

    def test_un_mutante_que_no_compila_es_invalido(self):
        self.assertEqual(self.estado(PRUEBA_FUERTE, MODULO.replace("a < limite", "a < limite;;; }")), "invalido")

    def test_un_mutante_que_no_termina_muere_por_tiempo(self):
        (self.dir / "modulo.c").write_text(MODULO)
        (self.dir / "prueba.c").write_text('#include "modulo.c"\nint main(void) { for (;;) ; }\n')
        self.assertEqual(m.evaluate(["gcc", "-o", "prueba", "prueba.c"], ["./prueba"], self.dir, 60, 1), "muerto")


if __name__ == "__main__":
    unittest.main()
