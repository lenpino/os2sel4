/* Output of the S13 image (Spec S13, R3). See s13sal.h. */

#include "s13sal.h"

static const char *actual = "?";
static char linea[128];
static ULONG largo;

static void poner(char c)
{
    if (largo < sizeof linea - 2)
        linea[largo++] = c;
}

static void poner_txt(const char *s)
{
    while (*s)
        poner(*s++);
}

static void empezar(const char *caso, const char *campo)
{
    largo = 0;
    poner_txt("S0 ");
    poner_txt(actual);
    poner('.');
    poner_txt(caso);
    poner(' ');
    poner_txt(campo);
    poner('=');
}

static void terminar(void)
{
    ULONG escrito;

    poner('\r');
    poner('\n');
    DosWrite(1, linea, largo, &escrito);
}

void __syscall s13_nombre(const char *nombre)
{
    actual = nombre;
}

void __syscall s13_dec(const char *caso, const char *campo, ULONG v)
{
    char t[10];
    int n = 0;

    empezar(caso, campo);
    do {
        t[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (n)
        poner(t[--n]);
    terminar();
}

void __syscall s13_hex(const char *caso, const char *campo, ULONG v)
{
    static const char digitos[] = "0123456789ABCDEF";
    int n = 8;

    empezar(caso, campo);
    poner('0');
    poner('x');
    while (n-- > 0)
        poner(digitos[(v >> (n * 4)) & 0xF]);
    terminar();
}
