/*
 * S12VER.EXE (Spec S12, R5; D-223, D-255, 3): the last program of the s12
 * image. After S12FIN.EXE ended with a write in progress:
 * - FIN.TMP opens with OPEN_SHARE_DENYREADWRITE: no open object of S12FIN is
 *   left on it (D-254, 2). Its size is what the chunks written before the
 *   end left (a whole number of windows, D-255, 4).
 * - Replaced with size 0, it takes the whole space limit in one DosWrite,
 *   and one more byte does not fit: the reservation of S12FIN was freed and
 *   the space is the limit again, as every other file of the image is empty.
 * scripts/s12_comprobar.py checks the values against files_space and
 * GEN_WINDOW_BITS (D-253, 3).
 */

#include "s0.h"

#ifndef S12_LIMITE
#error "S12_LIMITE: files_space of idl/servers.toml (scripts/s0-build.sh)"
#endif

#define LIMITE ((ULONG)S12_LIMITE)
#define OPEN_SHARE_DENYREADWRITE 0x10u
#define NADA 0xEEEEEEEEu

static const char fin[] = "FIN.TMP";

static APIRET abrir(const char *caso, ULONG flags, ULONG *h)
{
    ULONG a = NADA, tam = NADA;
    APIRET rc;

    *h = NADA;
    rc = DosOpen(fin, h, &a, 0, FILE_NORMAL, flags, OPEN_SHARE_DENYREADWRITE | OPEN_ACCESS_READWRITE, 0);
    s0_dec(caso, "apiret", rc);
    s0_hex(caso, "accion", a);
    if (rc == 0) {
        DosSetFilePtr(*h, 0, FILE_END, &tam);
        s0_hex(caso, "tam", tam);
        DosSetFilePtr(*h, 0, FILE_BEGIN, &tam);
    }
    return rc;
}

static void escribir(const char *caso, ULONG h, const void *b, ULONG n)
{
    ULONG cb = NADA, pos = NADA;

    s0_dec(caso, "apiret", DosWrite(h, b, n, &cb));
    s0_hex(caso, "pcb", cb);
    DosSetFilePtr(h, 0, FILE_CURRENT, &pos);
    s0_hex(caso, "pos", pos);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    UCHAR *buf = 0;
    ULONG h;

    (void)e;
    s0_ini("S12VER");
    if (DosAllocMem((void **)&buf, LIMITE, PAG_READ | PAG_WRITE | PAG_COMMIT) != 0)
        return 1;
    if (abrir("abrir", OPEN_ACTION_OPEN_IF_EXISTS, &h) != 0)
        return 1;
    DosClose(h);
    if (abrir("reemplazar", OPEN_ACTION_REPLACE_IF_EXISTS, &h) != 0)
        return 1;
    escribir("llenar", h, buf, LIMITE);
    escribir("uno", h, buf, 1);
    s0_dec("cerrar", "apiret", DosClose(h));
    if (abrir("vaciar", OPEN_ACTION_REPLACE_IF_EXISTS, &h) != 0)
        return 1;
    DosClose(h);
    return 0;
}
