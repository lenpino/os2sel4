/*
 * Output library of the S0 probes (Spec S0, R1; D-158). See s0.h.
 * Every line is built in a buffer and written with a single DosWrite.
 */

#include "s0.h"

#define LINEA_MAX 600u

static const char *nombre = "?";
static ULONG handle_salida = 1;
static char linea[LINEA_MAX];
static ULONG largo;

static const char digitos[] = "0123456789ABCDEF";

static void poner(char c)
{
    if (largo < LINEA_MAX - 2)
        linea[largo++] = c;
}

static void poner_txt(const char *s)
{
    while (*s)
        poner(*s++);
}

static void poner_hex(ULONG v, int n)
{
    poner('0');
    poner('x');
    while (n-- > 0)
        poner(digitos[(v >> (n * 4)) & 0xF]);
}

static void poner_dec(ULONG v)
{
    char t[10];
    int n = 0;

    do {
        t[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (n)
        poner(t[--n]);
}

static void poner_cadena(const char *s, ULONG max)
{
    poner('"');
    while (max-- && *s) {
        UCHAR c = (UCHAR)*s++;
        if (c >= 0x20 && c < 0x7F && c != '"' && c != '\\') {
            poner((char)c);
        } else {
            poner('\\');
            poner('x');
            poner(digitos[c >> 4]);
            poner(digitos[c & 0xF]);
        }
    }
    poner('"');
}

/* "S0 <PROBE>.<case> <field>=" */
static void empezar(const char *caso, const char *campo)
{
    largo = 0;
    poner_txt("S0 ");
    poner_txt(nombre);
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
    DosWrite(handle_salida, linea, largo, &escrito);
}

void __syscall s0_salida(ULONG handle)
{
    handle_salida = handle;
}

/* The name of the probe without the header line: a child of the probe that
 * writes into the output of its parent (Spec H7, R0). */
void __syscall s0_nombre(const char *sonda)
{
    nombre = sonda;
}

void __syscall s0_ini(const char *sonda)
{
    ULONG ver[3], r[4], vendor[4], ext;
    APIRET rc;

    nombre = sonda;
    rc = DosQuerySysInfo(11, 13, ver, sizeof ver);
    if (rc != 0)
        ver[0] = ver[1] = ver[2] = 0;
    s0_cpuid(0, r);
    vendor[0] = r[1];
    vendor[1] = r[3];
    vendor[2] = r[2];
    vendor[3] = 0;

    empezar("cabecera", "ver_major");
    poner_dec(ver[0]);
    poner_txt(" ver_minor=");
    poner_dec(ver[1]);
    poner_txt(" ver_rev=");
    poner_dec(ver[2]);
    poner_txt(" apiret=");
    poner_dec(rc);
    poner_txt(" cpu=");
    poner_cadena((const char *)vendor, 12);
    s0_cpuid(1, r);
    poner_txt(" cpu1_eax=");
    poner_hex(r[0], 8);
    poner_txt(" cpu1_ecx=");
    poner_hex(r[2], 8);
    poner_txt(" cpu1_edx=");
    poner_hex(r[3], 8);
    s0_cpuid(0x80000000u, r);
    ext = r[0];
    poner_txt(" cpu_ext=");
    poner_hex(ext, 8);
    poner_txt(" nx=");
    if (ext >= 0x80000001u) {
        s0_cpuid(0x80000001u, r);
        poner_dec((r[3] >> 20) & 1);
    } else {
        poner_txt("\"sin_hoja\"");
    }
    terminar();
}

void __syscall s0_hex(const char *caso, const char *campo, ULONG v)
{
    empezar(caso, campo);
    poner_hex(v, 8);
    terminar();
}

void __syscall s0_hex4(const char *caso, const char *campo, ULONG v)
{
    empezar(caso, campo);
    poner_hex(v & 0xFFFF, 4);
    terminar();
}

void __syscall s0_dec(const char *caso, const char *campo, ULONG v)
{
    empezar(caso, campo);
    poner_dec(v);
    terminar();
}

void __syscall s0_texto(const char *caso, const char *campo, const char *s, ULONG max)
{
    empezar(caso, campo);
    poner_cadena(s, max);
    terminar();
}

void __syscall s0_bytes(const char *caso, const char *campo, const void *p, ULONG n)
{
    const UCHAR *b = p;
    ULONG i;

    empezar(caso, campo);
    poner('"');
    for (i = 0; i < n; i++) {
        if (i)
            poner(' ');
        poner(digitos[b[i] >> 4]);
        poner(digitos[b[i] & 0xF]);
    }
    poner('"');
    terminar();
}

void __syscall s0_ctx_pila(ULONG base, ULONG tope)
{
    empezar("ctx", "pila");
    poner('"');
    poner_hex(base, 8);
    poner(' ');
    poner_hex(tope, 8);
    poner('"');
    terminar();
}

void __syscall s0_ctx_modulo(const char *modulo, ULONG ini, ULONG fin)
{
    empezar("ctx", "modulo");
    poner('"');
    poner_txt(modulo);
    poner(' ');
    poner_hex(ini, 8);
    poner(' ');
    poner_hex(fin, 8);
    poner('"');
    terminar();
}

void __syscall s0_ctx_hmod(const char *modulo, ULONG hmod)
{
    empezar("ctx", "hmod");
    poner('"');
    poner_txt(modulo);
    poner(' ');
    poner_hex(hmod, 8);
    poner('"');
    terminar();
}

const char * __syscall s0_args(const char *l)
{
    if (l == 0)
        return "";
    while (*l)
        l++;
    l++;
    while (*l == ' ')
        l++;
    return l;
}

static char mayuscula(char c)
{
    return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
}

int __syscall s0_es(const char *a, const char *b)
{
    while (*a && *a != ' ') {
        if (mayuscula(*a) != mayuscula(*b))
            return 0;
        a++;
        b++;
    }
    return *b == 0;
}

void __syscall s0_llenar(void *p, UCHAR v, ULONG n)
{
    UCHAR *b = p;

    while (n--)
        *b++ = v;
}

const char * __syscall s0_entorno(const char *e, const char *nombre)
{
    const char *n;

    if (e == 0)
        return 0;
    while (*e) {
        for (n = nombre; *n && mayuscula(*e) == mayuscula(*n); n++, e++)
            ;
        if (*n == 0 && *e == '=')
            return e + 1;
        while (*e)
            e++;
        e++;
    }
    return 0;
}

const char * __syscall s0_temporal(const char *entorno, const char *archivo)
{
    static char ruta[260];
    const char *tmp = s0_entorno(entorno, "TMP");
    ULONG n = 0;

    if (tmp == 0 || *tmp == 0)
        tmp = "C:";
    while (*tmp && n < sizeof ruta - 20)
        ruta[n++] = *tmp++;
    if (n > 0 && ruta[n - 1] != '\\')
        ruta[n++] = '\\';
    while (*archivo && n < sizeof ruta - 1)
        ruta[n++] = *archivo++;
    ruta[n] = 0;
    return ruta;
}
