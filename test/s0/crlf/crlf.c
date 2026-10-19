/*
 * CRLF.EXE (Spec S0, group C; D-63). Observes DosWrite only: writes "a\nb"
 * to a temporary file of a local disk (s0_temporal; S0, implementation
 * decision 10), reads the file back and writes its bytes in hexadecimal;
 * the file is deleted at the end. The printf variant is hello.exe, run by
 * S0.CMD as CRLF-HELLO (S0, implementation decision 11).
 */

#include "s0.h"

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    static const char texto[3] = { 'a', '\n', 'b' };
    static UCHAR leido[16];
    const char *ruta = s0_temporal(e->entorno, "S0CRLF.TMP");
    ULONG h = 0, accion, n = 0, pos;
    APIRET rc;

    s0_ini("CRLF");
    rc = DosOpen(ruta, &h, &accion, 0, FILE_NORMAL, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0);
    s0_dec("archivo", "apiret", rc);
    if (rc != 0)
        return 0;
    rc = DosWrite(h, texto, sizeof texto, &n);
    s0_dec("doswrite", "apiret", rc);
    s0_dec("doswrite", "escritos", n);
    DosSetFilePtr(h, 0, FILE_BEGIN, &pos);
    n = 0;
    s0_llenar(leido, 0xEE, sizeof leido);
    rc = DosRead(h, leido, sizeof leido, &n);
    s0_dec("leido", "apiret", rc);
    s0_dec("leido", "n", n);
    s0_bytes("leido", "bytes", leido, n <= sizeof leido ? n : sizeof leido);
    s0_dec("cerrar", "apiret", DosClose(h));
    s0_dec("borrar", "apiret", DosDelete(ruta));
    return 0;
}
