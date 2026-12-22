/*
 * H10A.EXE (Spec H10, H10a; D-343, 8, and its precision of 17 December 2026):
 * the guest of the h10a image, run by the startup list from the bootfs with
 * PATH=E:\;D:\ and LIBPATH E:\ then D:\ (test/h10a/servers.toml). Every case
 * runs a program of the FAT16 volume E: with DosExecPgm (EXEC_SYNC) and
 * writes its results on COM1 («H10A <case> <field>=<value>»):
 *   uno       E:\H10AUNO.EXE, which imports H10ADLL.DLL of E: through LIBPATH
 *   dos       E:\H10ADOS.EXE, another LX program of E:, without that DLL
 *   wtouch    E:\WTOUCH.EXE of N4 (Open Watcom, not developed by the
 *             project), without arguments as in H7 R5: it writes its usage on
 *             the handle 1 it inherits and ends with 1; its VIOCALLS.DLL and
 *             KBDCALLS.DLL come from D: through LIBPATH
 *   escritor  E:\H10ADOS.EXE open for writing by H10A: 32 (D-343, 5)
 *   malo      E:\MALO.EXE, a text that is not LX: 191 since the maintenance
 *             after H10c (D-203, precision of 21 December 2026; 193 before)
 *   sin_dll   E:\H10ANOD.EXE, which imports a DLL that no volume has: 2
 *   falla     E:\FALLA.EXE, whose second sector the device refuses to read
 *             (OS2_FILES_FALLA_LECTURA): the documented failure of a read
 * After every case, «retenido» opens the file of the case for writing: 0
 * means that no hold of a failed child remains (D-343, 5). «repetido» runs
 * the failing cases REPETICIONES times each and then «uno» again.
 * Constants: docs/fuentes.md, the rows of test/s0/lib/s0.h.
 */

#include "s0.h"

#define REPETICIONES 20u
/* As in test/s0/archivos/archivos.c and test/h10/h10.h (s0.h is not lengthened, D-293). */
#define OPEN_ACTION_FAIL_IF_NEW 0x00u

static char objeto[80];

/* "<prog>\0<arguments>\0\0" in a. */
static const char *armar(char *a, const char *prog, const char *args)
{
    char *d = a;

    while ((*d++ = *prog++) != 0)
        ;
    while ((*d++ = *args++) != 0)
        ;
    *d = 0;
    return a;
}

static APIRET ejecutar(const char *caso, const char *ruta, const char *prog, const char *args, int informar)
{
    char a[96];
    RESULTCODES r;
    APIRET rc;

    s0_llenar(objeto, 0, sizeof objeto);
    r.codeTerminate = r.codeResult = 0xEEEEEEEEu;
    rc = DosExecPgm(objeto, sizeof objeto, EXEC_SYNC, armar(a, prog, args), 0, &r, ruta);
    if (informar) {
        s0_dec(caso, "exec_rc", rc);
        s0_texto(caso, "objeto", objeto, sizeof objeto - 1);
        s0_hex(caso, "code_terminate", r.codeTerminate);
        s0_hex(caso, "code_result", r.codeResult);
    }
    return rc;
}

/* Opens ruta for writing (deny none) and closes it: the open of a held file gives 32. */
static void retenido(const char *caso, const char *ruta)
{
    ULONG h, accion;
    APIRET rc = DosOpen(ruta, &h, &accion, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW,
                        OPEN_SHARE_DENYNONE | OPEN_ACCESS_WRITEONLY, 0);

    s0_dec(caso, "retenido_rc", rc);
    if (rc == 0)
        DosClose(h);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG h, accion, i, fallos = 0;
    APIRET rc;

    (void)e;
    s0_ini("H10A");
    ejecutar("uno", "E:\\H10AUNO.EXE", "H10AUNO", "", 1);
    retenido("uno", "E:\\H10AUNO.EXE");
    retenido("uno", "E:\\H10ADLL.DLL");
    ejecutar("dos", "E:\\H10ADOS.EXE", "H10ADOS", "segundo programa", 1);
    retenido("dos", "E:\\H10ADOS.EXE");
    ejecutar("wtouch", "E:\\WTOUCH.EXE", "WTOUCH", "", 1);
    retenido("wtouch", "E:\\WTOUCH.EXE");
    /* A writer on the EXE: 32 before any byte is read (D-343, 5). */
    rc = DosOpen("E:\\H10ADOS.EXE", &h, &accion, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0);
    s0_dec("escritor", "open_rc", rc);
    ejecutar("escritor", "E:\\H10ADOS.EXE", "H10ADOS", "", 1);
    if (rc == 0)
        s0_dec("escritor", "close_rc", DosClose(h));
    ejecutar("escritor_despues", "E:\\H10ADOS.EXE", "H10ADOS", "tras cerrar", 1);
    /* An invalid LX, a missing DLL and a failure of the device during the read. */
    ejecutar("malo", "E:\\MALO.EXE", "MALO", "", 1);
    retenido("malo", "E:\\MALO.EXE");
    ejecutar("sin_dll", "E:\\H10ANOD.EXE", "H10ANOD", "", 1);
    retenido("sin_dll", "E:\\H10ANOD.EXE");
    ejecutar("falla", "E:\\FALLA.EXE", "FALLA", "", 1);
    retenido("falla", "E:\\FALLA.EXE");
    /* Repeated failed creations exhaust nothing (precision of D-343, 5). */
    for (i = 0; i < REPETICIONES; i++) {
        fallos += ejecutar("repetido", "E:\\MALO.EXE", "MALO", "", 0) != 0;
        fallos += ejecutar("repetido", "E:\\H10ANOD.EXE", "H10ANOD", "", 0) != 0;
        fallos += ejecutar("repetido", "E:\\FALLA.EXE", "FALLA", "", 0) != 0;
    }
    s0_dec("repetido", "fallos", fallos);
    ejecutar("repetido", "E:\\H10AUNO.EXE", "H10AUNO", "", 1);
    retenido("repetido", "E:\\MALO.EXE");
    retenido("repetido", "E:\\H10ANOD.EXE");
    retenido("repetido", "E:\\FALLA.EXE");
    s0_dec("fin", "ok", 1);
    return 0;
}
