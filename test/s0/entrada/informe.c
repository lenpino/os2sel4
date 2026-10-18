/*
 * Report of ENTRADA.EXE (Spec S0, group A): writes the state that
 * entrada.asm saved at the entry of the EXE. Derived fields:
 *   derivado.pila_tam       pstacklimit - pstack (decimal)
 *   derivado.esp_bajo_tope  pstacklimit - ESP at entry (decimal)
 *   derivado.tib2_en_bloque 1 if the 0x10 bytes at fs:[0Ch] equal
 *                           fs:[18h..27h] (TIB2 at +0x18 of the block, D-40)
 *   entorno.*               layout of the environment block (D-38): see
 *                           entorno()
 */

#include "s0.h"

typedef struct {
    ULONG gen[8];       /* eax, ebx, ecx, edx, esi, edi, ebp, esp */
    ULONG efl;
    ULONG seg[6];       /* cs, ds, es, ss, fs, gs */
    ULONG pila[5];      /* [ESP+0..16] */
    ULONG lslok;
    ULONG lsl;
    UCHAR tib[0x30];
    UCHAR tib2[0x10];
} ESTADO;

static const char *const n_gen[8] = { "eax", "ebx", "ecx", "edx", "esi", "edi", "ebp", "esp" };
static const char *const n_seg[6] = { "cs", "ds", "es", "ss", "fs", "gs" };
static const char *const n_pila[5] = { "p0", "p4", "p8", "p12", "p16" };
static const char *const n_tib[6] = { "pexchain", "pstack", "pstacklimit", "ptib2", "version", "ordinal" };

static ULONG u32(const UCHAR *p)
{
    return p[0] | ((ULONG)p[1] << 8) | ((ULONG)p[2] << 16) | ((ULONG)p[3] << 24);
}

static ULONG u16(const UCHAR *p)
{
    return p[0] | ((ULONG)p[1] << 8);
}

/* Environment (D-38). Without assuming how an empty environment ends: if
 * [ESP+16] is less than 64 KB after [ESP+12], the string that ends right
 * before it is taken as the program path, and the two bytes before that
 * string are written (00 00 if the environment ends there). */
static void entorno(const ESTADO *s)
{
    const char *env = (const char *)s->pila[3];
    const char *lin = (const char *)s->pila[4];
    const char *ruta;

    if (env == 0)
        return;
    s0_bytes("entorno", "inicio", env, 8);
    if (lin <= env + 2 || (ULONG)(lin - env) >= 0x10000 || lin[-1] != 0) {
        s0_dec("entorno", "contiguo", 0);
        return;
    }
    ruta = lin - 1;
    while (ruta > env && ruta[-1] != 0)
        ruta--;
    s0_dec("entorno", "contiguo", 1);
    s0_texto("entorno", "ruta", ruta, 260);
    s0_hex("entorno", "ruta_off", (ULONG)(ruta - env));
    s0_hex("entorno", "linea_off", (ULONG)(lin - env));
    if (ruta >= env + 2)
        s0_bytes("entorno", "antes_ruta", ruta - 2, 2);
}

void __syscall informe(const ESTADO *s)
{
    const char *linea = (const char *)s->pila[4];
    ULONG i, base, tope;

    s0_ini("ENTRADA");
    for (i = 0; i < 8; i++)
        s0_hex("reg", n_gen[i], s->gen[i]);
    s0_hex("reg", "efl", s->efl);
    for (i = 0; i < 6; i++)
        s0_hex4("reg", n_seg[i], s->seg[i]);
    for (i = 0; i < 5; i++)
        s0_hex("pila", n_pila[i], s->pila[i]);
    s0_dec("lsl150b", "ok", s->lslok);
    s0_hex("lsl150b", "limite", s->lsl);
    for (i = 0; i < 6; i++)
        s0_hex("tib", n_tib[i], u32(s->tib + 4 * i));
    s0_hex("tib2", "ultid", u32(s->tib2));
    s0_hex("tib2", "ulpri", u32(s->tib2 + 4));
    s0_hex("tib2", "version", u32(s->tib2 + 8));
    s0_hex4("tib2", "mccount", u16(s->tib2 + 12));
    s0_hex4("tib2", "mcforceflag", u16(s->tib2 + 14));
    s0_bytes("bloque", "bytes", s->tib, 0x30);

    base = u32(s->tib + 4);
    tope = u32(s->tib + 8);
    s0_ctx_pila(base, tope);
    s0_dec("derivado", "pila_tam", tope - base);
    s0_dec("derivado", "esp_bajo_tope", tope - s->gen[7]);
    for (i = 0; i < 0x10 && s->tib2[i] == s->tib[0x18 + i]; i++)
        ;
    s0_dec("derivado", "tib2_en_bloque", i == 0x10);

    entorno(s);
    if (linea) {
        s0_texto("linea", "programa", linea, 260);
        s0_texto("linea", "args", s0_args(linea), 260);
    }
}
