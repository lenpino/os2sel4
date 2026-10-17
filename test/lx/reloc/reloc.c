/*
 * Relocation test DLL (Spec S6a, R5; D-70): absolute internal references
 * (pointer tables to data and to functions) and relative ones (call to
 * another in the OTRO_CODE code object). Linked twice, with bases B1 and B2
 * (test/lx/Makefile).
 */

/* cruce goes first in the data object: with 4094 filler bytes, pointer p
 * takes offsets 0FFEh to 1001h and its fixup crosses the page boundary
 * (LX §2.12, negative offset in the next page). */
#pragma pack(1)
struct cruce {
    char relleno[4094];
    int *p;
};
#pragma pack()

extern int dato_b;
struct cruce cruce = { { 0 }, &dato_b };

extern int otra(int x);

int dato_a = 1, dato_b = 2;

static int suma(int x)
{
    return x + dato_a;
}

int (*tabla_f[2])(int) = { suma, otra };
int *tabla_d[2] = { &dato_a, &dato_b };

int __export __syscall Prueba(int x)
{
    return otra(x) + tabla_f[0](x) + *tabla_d[1] + *cruce.p;
}
