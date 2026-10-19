/*
 * SEEK.EXE (Spec S0, group C; values 1 and 87 of S8). Runs on ArcaOS only.
 * On a temporary file of a local disk (s0_temporal; S0, implementation
 * decision 10), deleted at the end:
 *   metodo_3, metodo_ffffffff   DosSetFilePtr(h, 0, method)
 *   negativo                    DosSetFilePtr(h, -1, FILE_BEGIN)
 *   a_7fffffff                  DosSetFilePtr(h, 0x7FFFFFFF, FILE_BEGIN)
 *   mas_1                       then (h, 1, FILE_CURRENT): over 2 GB
 *   mas_7fffffff                then (h, 0x7FFFFFFF, FILE_CURRENT)
 *   mas_1b                      then (h, 1, FILE_CURRENT): over 4 GB
 *   fin_menos_1                 DosSetFilePtr(h, -1, FILE_END)
 * On the console (DosOpen of CON): methods 0 to 3 with offset 0
 * (con_metodo_N). Every case writes APIRET and the position (0xEEEEEEEE if
 * the call does not write it).
 */

#include "s0.h"

static void mover(const char *caso, ULONG h, long ib, ULONG metodo)
{
    ULONG pos = 0xEEEEEEEEu;

    s0_dec(caso, "apiret", DosSetFilePtr(h, ib, metodo, &pos));
    s0_hex(caso, "pos", pos);
}

static ULONG abrir(const char *caso, const char *nombre, ULONG accion_pedida)
{
    ULONG h = 0, accion = 0;
    APIRET rc = DosOpen(nombre, &h, &accion, 0, FILE_NORMAL, accion_pedida,
                        OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0);

    s0_dec(caso, "apiret", rc);
    s0_dec(caso, "accion", accion);
    return rc == 0 ? h : 0xFFFFFFFFu;
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    static char caso[] = "con_metodo_0";
    const char *ruta = s0_temporal(e->entorno, "S0SEEK.TMP");
    ULONG h, m;

    s0_ini("SEEK");
    h = abrir("archivo", ruta, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS);
    if (h != 0xFFFFFFFFu) {
        mover("metodo_3", h, 0, 3);
        mover("metodo_ffffffff", h, 0, 0xFFFFFFFFu);
        mover("negativo", h, -1, FILE_BEGIN);
        mover("a_7fffffff", h, 0x7FFFFFFF, FILE_BEGIN);
        mover("mas_1", h, 1, FILE_CURRENT);
        mover("mas_7fffffff", h, 0x7FFFFFFF, FILE_CURRENT);
        mover("mas_1b", h, 1, FILE_CURRENT);
        mover("fin_menos_1", h, -1, FILE_END);
        s0_dec("cerrar", "apiret", DosClose(h));
        s0_dec("borrar", "apiret", DosDelete(ruta));
    }
    h = abrir("consola", "CON", OPEN_ACTION_OPEN_IF_EXISTS);
    if (h != 0xFFFFFFFFu) {
        for (m = 0; m < 4; m++) {
            caso[11] = (char)('0' + m);
            mover(caso, h, 0, m);
        }
        DosClose(h);
    }
    return 0;
}
