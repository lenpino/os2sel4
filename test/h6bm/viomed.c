/*
 * VIOMED.EXE (Spec H6b, R6; D-279, 4): VioGetCurPos of VIOCALLS against
 * VioGetCurPos of TEXT32, with equivalent arguments (two output pointers and
 * hvio 0) and the same work in the server (text.cursor_get), in batches.
 *   vacia16  the 16-bit loop of abi16asm.asm on an empty entry with the same
 *            frame (10 bytes): the loop without the VMCALL
 *   cur16    the same loop on VIOCALLS.9, from 16-bit code with 16:16
 *            pointers in two selectors
 *   cur32    a C loop on TEXT32.12, with flat pointers
 *   par16, par32  cur16 and cur32 again, in alternation batch by batch,
 *            with the same batch and 201 batches each (Spec H6b, R8: the
 *            tail of the 16-bit path in equivalent conditions)
 * VioGetCurPos does not change the screen, so the console stays in stream
 * mode and the lines of the report go to COM1 unchanged.
 */

#include "abi16.h"
#include "text32.h"
#define MEDIDA_PAR   /* med_par of medida.h */
#include "medida.h"

#define K64 0x10000u
#define SP_BUCLE 0xF000u

static UCHAR *pila, *datos;
static ULONG fallas, errores;

static void pon32(UCHAR *d, ULONG v)
{
    d[0] = (UCHAR)v;
    d[1] = (UCHAR)(v >> 8);
    d[2] = (UCHAR)(v >> 16);
    d[3] = (UCHAR)(v >> 24);
}

static ULONG p16(const void *p)
{
    return (((ULONG)p >> 13) | 7u) << 16 | ((ULONG)p & 0xFFFFu);
}

static ULONG bucle16(ULONG entrada, ULONG lote)
{
    UCHAR *c = pila + ABI_CTL;
    ULONG ini;

    pon32(c + ABI_C_DESTINO, abi_dir16(entrada));
    pon32(c + ABI_B_VECES, lote);
    pon32(c + ABI_B_P1, p16(datos + 0x100));
    pon32(c + ABI_B_P2, p16(datos + 0x200));
    ini = sk_rdtsc();
    abi_llamar((ULONG)pila, SP_BUCLE, ABI_BUCLE);
    ini = sk_rdtsc() - ini;
    errores += (ULONG)c[ABI_B_ERRORES] | (ULONG)c[ABI_B_ERRORES + 1] << 8 | (ULONG)c[ABI_B_ERRORES + 2] << 16 |
               (ULONG)c[ABI_B_ERRORES + 3] << 24;
    return ini;
}

static ULONG lote_vacia16(ULONG lote)
{
    return bucle16(ABI_E_VACIA, lote);
}

static ULONG lote_cur16(ULONG lote)
{
    return bucle16(ABI_E_GETCURPOS, lote);
}

static ULONG lote_cur32(ULONG lote)
{
    ULONG i, fila, col, ini = sk_rdtsc();

    for (i = 0; i < lote; i++) {
        if (VioGetCurPos(&fila, &col, 0) != 0)
            errores++;
    }
    return sk_rdtsc() - ini;
}

static void serie(const char *caso, med_lote_fn f)
{
    errores = 0;
    med_serie(caso, f);
    s0_dec(caso, "errores", errores);
    if (errores != 0)
        fallas++;
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    (void)e;
    s0_ini("VIOMED");
    if (DosAllocMem((void **)&pila, K64, PAG_READ | PAG_WRITE | PAG_COMMIT) != 0 ||
        DosAllocMem((void **)&datos, K64, PAG_READ | PAG_WRITE | PAG_COMMIT) != 0 || ((ULONG)pila & (K64 - 1)) != 0) {
        s0_dec("alloc", "falla", 1);
        return 1;
    }
    serie("vacia16", lote_vacia16);
    serie("cur16", lote_cur16);
    serie("cur32", lote_cur32);
    errores = 0;
    med_par("par16", lote_cur16, "par32", lote_cur32);
    s0_dec("par", "errores", errores);
    if (errores != 0)
        fallas++;
    s0_dec("fin", "fallas", fallas);
    return fallas == 0 ? 0u : 1u;
}
