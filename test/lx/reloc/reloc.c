/*
 * DLL de prueba de reubicación (Spec S6a, R5; D-70): referencias internas
 * absolutas (tablas de punteros a datos y a funciones) y relativas (llamada
 * a otra en el objeto de código OTRO_CODE). Se enlaza dos veces, con bases
 * B1 y B2 (test/lx/Makefile).
 */

/* cruce va primero en el objeto de datos: con 4094 bytes de relleno, el
 * puntero p ocupa los offsets 0FFEh a 1001h y su fixup cruza el límite de
 * página (LX §2.12, offset negativo en la página siguiente). */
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
