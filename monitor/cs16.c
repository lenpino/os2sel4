/*
 * VMCALL from 16-bit code and the log lines of abnormal events (Spec H6b,
 * sections 5 and 7). See cs16.h.
 */

#include "cs16.h"
#include "selectores.h"

int cs16_marco(const struct cs16_pila *ss, uint32_t n, uint32_t *lineal)
{
    uint32_t sp = ss->esp & 0xFFFFu, fin;

    if (ss->acceso & (CS16_AR_INUTILIZABLE | CS16_AR_D) || n > 0xFFFFu)
        return 0;
    fin = sp + CS16_RETORNO + n - 1u;   /* last byte of the frame */
    if (fin > 0xFFFFu)
        return 0;
    if ((ss->acceso & CS16_AR_DATOS_ABAJO) == CS16_AR_ES_ABAJO) {
        /* Expand-down with B clear: valid offsets are limit + 1 to 0xFFFF. */
        if (sp <= ss->limite)
            return 0;
    } else if (fin > ss->limite) {
        return 0;
    }
    *lineal = ss->base + sp + CS16_RETORNO;
    return 1;
}

int cs16_plano(const struct cs16_cs *c)
{
    return c->sel == SEL_CODIGO;
}

uint32_t cs16_lineal(const struct cs16_cs *c)
{
    return c->base + c->eip;
}

/* --- Lines ------------------------------------------------------------------------------ */

static void texto(struct cs16_linea *l, const char *s)
{
    while (*s != '\0' && l->n + 1u < CS16_LINEA)
        l->t[l->n++] = *s++;
    l->t[l->n] = '\0';
}

/* Same format as kal42_put_hex: 0x and lowercase digits, without leading zeros. */
static void hex(struct cs16_linea *l, const char *antes, uint32_t v)
{
    char d[9];
    int i = 0;

    texto(l, antes);
    do {
        d[i++] = "0123456789abcdef"[v & 0xFu];
        v >>= 4;
    } while (v != 0);
    texto(l, "0x");
    while (i > 0 && l->n + 1u < CS16_LINEA)
        l->t[l->n++] = d[--i];
    l->t[l->n] = '\0';
}

static void dec(struct cs16_linea *l, uint32_t v)
{
    char d[10];
    int i = 0;

    do {
        d[i++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v != 0);
    while (i > 0 && l->n + 1u < CS16_LINEA)
        l->t[l->n++] = d[--i];
    l->t[l->n] = '\0';
}

static void inicio(struct cs16_linea *l, const char *s)
{
    l->n = 0;
    l->t[0] = '\0';
    texto(l, s);
}

/* Section 7: the suffix of a line, only when CS is not the flat code, and the end of line. */
static void fin(struct cs16_linea *l, const struct cs16_cs *c)
{
    if (!cs16_plano(c)) {
        hex(l, " cs=", c->sel);
        hex(l, " lineal=", cs16_lineal(c));
    }
    texto(l, "\n");
}

void cs16_linea_selector(struct cs16_linea *l, uint32_t error, const struct cs16_cs *c)
{
    inicio(l, "");
    hex(l, "monitor: selector ", error);
    hex(l, " eip=", c->eip);
    fin(l, c);
}

void cs16_linea_desconocido(struct cs16_linea *l, uint32_t eax, const char *dll, const struct cs16_cs *c)
{
    inicio(l, "");
    hex(l, "monitor: VMCALL desconocido eax=", eax);
    hex(l, " eip=", c->eip);
    if (dll != 0) {
        texto(l, " ");
        texto(l, dll);
        texto(l, ".");
        dec(l, eax & 0xFFFFu);
    }
    fin(l, c);
}

void cs16_linea_excepcion(struct cs16_linea *l, uint32_t kind, uint32_t vector, uint32_t error,
                          const struct cs16_cs *c)
{
    inicio(l, "monitor: excepción tipo=");
    dec(l, kind);
    hex(l, " vector=", vector);
    hex(l, " error=", error);
    hex(l, " eip=", c->eip);
    fin(l, c);
}

void cs16_linea_puntero(struct cs16_linea *l, uint32_t id_dll, uint32_t ordinal, uint32_t addr,
                        const struct cs16_cs *c)
{
    inicio(l, "");
    hex(l, "monitor: excepción de puntero dll=", id_dll);
    hex(l, " ordinal=", ordinal);
    hex(l, " addr=", addr);
    fin(l, c);
}
