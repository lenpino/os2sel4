/*
 * ABREEXE.EXE (Spec H7, R0; S0 group L; D-152, D-280, P7 of H7): the
 * program opens its own executable while it runs, and writes the names it
 * sees for itself. Dual. It is evidence for the rule of path resolution of
 * P7 (a consistent view between loading an executable and opening it with
 * DosOpen); it decides nothing. It never opens its executable in a mode
 * that could change it (no OPEN_ACTION_REPLACE_IF_EXISTS, no DosWrite).
 *
 * Cases:
 *   nombres    DosQueryModuleName of the hmod of [ESP+4] (D-37): APIRET and
 *              text; with cbName 4 and with the exact length (no room for
 *              the zero); argv0 (first string of [ESP+16]); the text after
 *              the double zero of the environment block ([ESP+12])
 *   actual     DosQueryCurrentDisk (disk number) and DosQueryCurrentDir
 *   abrir_<a><s>  DosOpen(OPEN_ACTION_OPEN_IF_EXISTS) of the module name
 *              with access a (r, w, rw) and share mode s (drw, dw, dr, dn):
 *              APIRET, action and, if it opened, the first two bytes (only
 *              with read access) and the size (DosSetFilePtr FILE_END)
 *   doble      two opens at once: read and deny write, then read and deny
 *              none
 *   argv0, solo_nombre, minusculas   DosOpen read-only, deny none, of
 *              argv0 as given, of the bare name ABREEXE.EXE (resolved from
 *              the current directory) and of the module name in lowercase
 * Variant LOCAL of S0.CMD: the same EXE copied to a folder of %TMP% on the
 * boot drive and run by its full path, with the current directory in Y:.
 */

#include "s0.h"

#define NADA 0xEEEEEEEEu

static char nombre[264];
static char otro[264];

static ULONG largo(const char *s)
{
    ULONG n = 0;

    while (s[n])
        n++;
    return n;
}

static APIRET abrir(const char *c, const char *ruta, ULONG modo, ULONG leer)
{
    ULONG h = NADA, accion = NADA, n, tam = NADA;
    char b[2];
    APIRET rc;

    rc = DosOpen(ruta, &h, &accion, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS, modo, 0);
    s0_dec(c, "apiret", rc);
    if (rc != 0)
        return rc;
    s0_dec(c, "accion", accion);
    if (leer) {
        n = 0;
        b[0] = b[1] = 0;
        s0_dec(c, "leer", DosRead(h, b, 2, &n));
        s0_texto(c, "bytes", b, n);
    }
    s0_dec(c, "fin", DosSetFilePtr(h, 0, FILE_END, &tam));
    s0_dec(c, "tam", tam);
    DosClose(h);
    return 0;
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    static const char *const acc[3] = { "r", "w", "rw" };
    static const char *const com[4] = { "drw", "dw", "dr", "dn" };
    static const ULONG vacc[3] = { OPEN_ACCESS_READONLY, OPEN_ACCESS_WRITEONLY, OPEN_ACCESS_READWRITE };
    static const ULONG vcom[4] = { OPEN_SHARE_DENYREADWRITE, OPEN_SHARE_DENYWRITE, OPEN_SHARE_DENYREAD,
                                   OPEN_SHARE_DENYNONE };
    const char *p;
    char caso[16];
    ULONG i, j, k, disco = NADA, mapa, cb, h1 = NADA, h2 = NADA, accion;
    APIRET rc;

    s0_ini("ABREEXE");

    s0_llenar(nombre, 0, sizeof nombre);
    rc = DosQueryModuleName(e->hmod, sizeof nombre, nombre);
    s0_dec("nombres", "modulo_apiret", rc);
    s0_texto("nombres", "modulo", nombre, sizeof nombre);
    s0_dec("nombres", "corto_apiret", DosQueryModuleName(e->hmod, 4, otro));
    s0_dec("nombres", "justo_apiret", DosQueryModuleName(e->hmod, largo(nombre), otro));
    s0_texto("nombres", "argv0", e->linea, 260);
    p = e->entorno;
    while (p[0] || p[1])
        p++;
    s0_texto("nombres", "tras_entorno", p + 2, 260);

    rc = DosQueryCurrentDisk(&disco, &mapa);
    s0_dec("actual", "disco_apiret", rc);
    s0_dec("actual", "disco", disco);
    cb = sizeof otro;
    s0_llenar(otro, 0, sizeof otro);
    rc = DosQueryCurrentDir(0, otro, &cb);
    s0_dec("actual", "dir_apiret", rc);
    s0_texto("actual", "dir", otro, sizeof otro);

    for (i = 0; i < 3; i++)
        for (j = 0; j < 4; j++) {
            p = "abrir_";
            for (k = 0; p[k]; k++)
                caso[k] = p[k];
            for (p = acc[i]; *p; )
                caso[k++] = *p++;
            for (p = com[j]; *p; )
                caso[k++] = *p++;
            caso[k] = 0;
            abrir(caso, nombre, vacc[i] | vcom[j], i != 1);
        }

    rc = DosOpen(nombre, &h1, &accion, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS,
                 OPEN_SHARE_DENYWRITE | OPEN_ACCESS_READONLY, 0);
    s0_dec("doble", "primero", rc);
    s0_dec("doble", "segundo", DosOpen(nombre, &h2, &accion, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS,
                                       OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, 0));
    if (rc == 0)
        DosClose(h1);
    if (h2 != NADA)
        DosClose(h2);

    abrir("argv0", e->linea, OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, 1);
    abrir("solo_nombre", "ABREEXE.EXE", OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, 1);
    for (i = 0; nombre[i]; i++)
        otro[i] = (char)(nombre[i] >= 'A' && nombre[i] <= 'Z' ? nombre[i] + 32 : nombre[i]);
    otro[i] = 0;
    abrir("minusculas", otro, OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, 1);
    return 0;
}
