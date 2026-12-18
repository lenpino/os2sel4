/*
 * Search of the EXE of DosExecPgm (Spec H7, R2; cp1.inf, toc:453; D-291, 3;
 * decision 1 of the stop of R2 in the Spec H7): see os2exec.h. The candidate
 * paths go through the file names of the facade (lib/os2name: the current
 * directory is C:\, D-254, 4; C: is ram and D: is bootfs, D-288) and files
 * says whether they exist. This search is only for the EXE; the DLLs are
 * searched in LIBPATH by the load (Spec H10, H10a; D-343, 7). Since H10a the
 * EXE may be in any volume (D-343, 4).
 */

#include "os2exec.h"
#include "os2name.h"

#define ERROR_FILE_NOT_FOUND 2u   /* bseerr.h; D-203 */

/* 1 if nombre is fully qualified for cp1.inf, toc:453: «:» or «\» in the second position. */
static int calificado(const char *nombre, uint32_t len)
{
    return len >= 2 && (nombre[1] == ':' || nombre[1] == '\\');
}

/*
 * Looks at one candidate (dir, dlen bytes, may be empty, then nombre): 1 and
 * the result in *r if it names an entry of a volume, 0 to go on.
 */
static int candidato(struct os2exec *x, const char *dir, uint32_t dlen, const char *nombre, uint32_t len,
                     char *boot, uint32_t *boot_len, uint32_t *r)
{
    static const char bootfs[] = OS2NAME_VOLUMEN_D;
    char c[OS2NAME_CCHMAXPATH];
    uint32_t vol;
    char canon[OS2NAME_CANON_MAX];
    uint32_t n = 0, clen = 0, d = 0, i, sep = dlen != 0 && dir[dlen - 1] != '\\' && dir[dlen - 1] != ':';

    if (dlen + sep + len >= sizeof c)
        return 0;   /* longer than CCHMAXPATH: no file of a volume has it */
    for (i = 0; i < dlen; i++)
        c[n++] = dir[i];
    if (sep)
        c[n++] = '\\';
    for (i = 0; i < len; i++)
        c[n++] = nombre[i];
    if (os2name_canonico(c, n, canon, &clen) != OS2NAME_OK)
        return 0;   /* a drive, a subdirectory or a name that no volume has */
    if (x->ops->files_existe(x->ops->ctx, canon, clen, &d) != OS_OK || d != 0)
        return 0;
    /* The length of the volume prefix: the second «/» of the canonical path. */
    for (vol = 1; vol < clen && canon[vol] != '/'; vol++)
        ;
    if (vol >= clen || clen - vol - 1 >= OS2EXEC_MAX_NOMBRE)
        return 0;   /* a name that the registry cannot keep */
    for (i = 0; i + 1 < sizeof bootfs && i < clen && canon[i] == bootfs[i]; i++)
        ;
    /* In the bootfs, the name alone, as the startup list gives it (D-149); elsewhere the canonical path. */
    i = i + 1 == sizeof bootfs ? i : 0;
    for (*boot_len = 0; i < clen; i++)
        boot[(*boot_len)++] = canon[i];
    *r = 0;
    return 1;
}

uint32_t os2exec_buscar_exe(struct os2exec *x, const char *nombre, uint32_t len, const char *path, uint32_t path_len,
                            char *boot, uint32_t *boot_len)
{
    uint32_t r = ERROR_FILE_NOT_FOUND, i, ini;

    *boot_len = 0;
    if (len == 0)
        return ERROR_FILE_NOT_FOUND;
    /* Fully qualified, or the current directory first. */
    if (candidato(x, "", 0, nombre, len, boot, boot_len, &r) || calificado(nombre, len))
        return r;
    /* Then every drive:directory of the PATH of the parent, in order. */
    for (ini = 0, i = 0; i <= path_len; i++) {
        if (i < path_len && path[i] != ';')
            continue;
        if (i > ini && candidato(x, path + ini, i - ini, nombre, len, boot, boot_len, &r))
            return r;
        ini = i + 1;
    }
    return ERROR_FILE_NOT_FOUND;
}
