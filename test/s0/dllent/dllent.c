/*
 * DLLENT.EXE (Spec S0, group A; D-150): imports DLLENTA.DLL and DLLENTB.DLL,
 * which import DLLENTL.DLL. Every entry routine (INITINSTANCE) saves its
 * registers, EFLAGS and [ESP+0..8] and notes itself in DLLENTL; this program
 * writes the initialization order and every state. The stack of the program
 * goes to a context line, so that ESP of every routine compares as a class
 * (D-150: initialization with the stack of the program).
 */

#include "s0.h"

typedef struct {
    const char *nombre;
    const ULONG *est;
} PAR;

typedef struct {
    ULONG n;
    PAR par[8];
} LISTA;

const LISTA * __syscall DllentaOrden(void);
ULONG __syscall DllentaLetra(void);
ULONG __syscall DllentbLetra(void);

static const char *const campos[18] = {
    "eax", "ebx", "ecx", "edx", "esi", "edi", "ebp", "esp", "efl",
    "cs", "ds", "es", "ss", "fs", "gs", "p0", "p4", "p8"
};

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    const LISTA *l;
    ULONG i, j, distintos = 1;

    (void)e;
    s0_ini("DLLENT");
    s0_ctx_pila(s0_fs(4), s0_fs(8));
    s0_hex("letras", "a", DllentaLetra());
    s0_hex("letras", "b", DllentbLetra());
    l = DllentaOrden();
    s0_dec("orden", "n", l->n);
    for (i = 0; i < l->n && i < 8; i++) {
        static char campo[] = "i0";
        campo[1] = (char)('0' + i);
        s0_texto("orden", campo, l->par[i].nombre, 8);
    }
    for (i = 0; i < l->n && i < 8; i++) {
        for (j = 0; j < 18; j++) {
            if (j >= 9 && j <= 14)
                s0_hex4(l->par[i].nombre, campos[j], l->par[i].est[j]);
            else
                s0_hex(l->par[i].nombre, campos[j], l->par[i].est[j]);
        }
        for (j = 0; j < i; j++)
            if (l->par[j].est[16] == l->par[i].est[16] || l->par[i].est[16] == 0)
                distintos = 0;
    }
    s0_dec("derivado", "p4_distintos", distintos);
    return 0;
}
